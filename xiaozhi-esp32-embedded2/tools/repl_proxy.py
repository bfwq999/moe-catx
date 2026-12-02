#!/usr/bin/env python3
# QEMU UART1(REPL) 断线可重连代理。
#
# 背景（修复 QEMU tcp serial 断线后 guest 侧 VFS 不复位的坑）：
#   若让 QEMU 以 server 模式直接暴露 tcp::5557 供用户 nc，存在两层问题：
#   ① 用户断开后 QEMU chardev 回到断开态，ESP-IDF 的 UART1 console VFS 不会自动复位，
#      表现为"连上了但 REPL 无响应 / 输入不回显"（即"启动中能进、断开后再连卡住"）；
#   ② 若旧客户端异常消失（半开连接、未发 FIN），QEMU 不会察觉 chardev 仍处 connected 态，
#      不再 accept 5557 上的新连接——新连接堆在 backlog 里，nc 永远"卡在连接中"。
#   本代理让 QEMU 改为 client 模式（-serial tcp:127.0.0.1:5556,reconnect=2）主动连接代理：
#   链路断了 QEMU 自己知道、reconnect 自动重连，从根上绕开"server 模式不 accept 新连接"的坑。
#
# 本代理的职责：
#   - 用户入口监听 5557（用户仍 `nc localhost 5557`，习惯不变）；
#   - 接收 QEMU 的 client 连接（5556），桥接两侧；
#   - 用户侧断开只关"用户↔代理"这一段，QEMU↔代理连接保持；
#   - 用户随时断开、再连；QEMU 断线重连后，正在使用的用户会话自动跟随新连接（无需重连 5557）。
#
# 历史教训（勿回退）：
#   曾在 accept 后用 conn.recv(1) 做"断线检测"——该调用会偷走 QEMU 发来的第一个字节
#   （REPL banner 的 '\r'），并在收到数据时把 qemu_sock 误置空，导致 REPL 首字节丢失、
#   用户命令被丢弃。断线检测的正确位置是"真正读数据的转发线程"（recv 返回 b'' 才是真断开）。
#
# 内部端口约定：5555=UART0 日志(QEMU server)、5556=QEMU↔代理 内部、5557=用户 REPL 入口(代理 server)。

import socket
import threading
import time
import sys
import signal

# 内部端口：QEMU(client) ↔ 代理。仅本机，不对外暴露。
QEMU_HOST, QEMU_PORT = "127.0.0.1", 5556
# 用户入口：保持原 5557，与历史使用习惯一致（端口纪律：用户日常 REPL 端口）。
USER_HOST, USER_PORT = "0.0.0.0", 5557

qemu_sock = None
qemu_lock = threading.Lock()


def log(msg):
    print(f"[repl_proxy] {msg}", flush=True)


def get_qemu():
    with qemu_lock:
        return qemu_sock


def set_qemu(conn):
    """登记新的 QEMU 连接，关闭并淘汰旧连接。"""
    global qemu_sock
    with qemu_lock:
        old = qemu_sock
        qemu_sock = conn
    if old is not None and old is not conn:
        try:
            old.close()
        except OSError:
            pass


def clear_qemu(conn):
    """仅在 qemu_sock 仍指向 conn 时置空（防误清掉已重连的新连接）。"""
    global qemu_sock
    with qemu_lock:
        if qemu_sock is conn:
            qemu_sock = None


def start_qemu_listener():
    """常驻监听 QEMU 的 client 连接（单连接）。

    只登记连接、不读任何字节——数据转发全部交给各用户会话线程；
    QEMU 断开后由其 reconnect 自动重连，此处 accept 到新连接即完成更新。
    """
    ls = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
    ls.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    ls.bind((QEMU_HOST, QEMU_PORT))
    ls.listen(1)
    log(f"等待 QEMU 连接 {QEMU_HOST}:{QEMU_PORT} ...")
    while True:
        try:
            conn, addr = ls.accept()
        except OSError:
            break
        set_qemu(conn)
        log(f"QEMU 已连接 ({addr[0]}:{addr[1]})")


def pipe_user_to_qemu(user_sock):
    """用户 → QEMU：动态取当前 qemu_sock（QEMU 重连后自动指向新连接）；无连接则丢弃。"""
    try:
        while True:
            data = user_sock.recv(4096)
            if not data:
                return
            dst = get_qemu()
            if dst is not None:
                dst.sendall(data)
    except OSError:
        return


def pipe_qemu_to_user(user_sock):
    """QEMU → 用户：自动跟随当前 qemu_sock。

    当前连接 recv 返回 b''/异常 = 真断开：清理后等待 QEMU reconnect 重连，
    用户会话保持存活、自动接到新连接，无需断开重连 5557。
    """
    while True:
        q = get_qemu()
        if q is None:
            time.sleep(0.05)
            continue
        try:
            data = q.recv(4096)
        except OSError:
            clear_qemu(q)
            continue
        if not data:
            clear_qemu(q)
            try:
                q.close()
            except OSError:
                pass
            log("QEMU 连接断开，等待重连...")
            continue
        try:
            user_sock.sendall(data)
        except OSError:
            return  # 用户已断开，会话结束（QEMU 侧连接保持）


def handle_user(user_sock):
    """单个用户会话：用户断开即结束，但 QEMU 侧连接保持。"""
    log("用户已连接")
    q = get_qemu()
    if q is None:
        try:
            user_sock.sendall("[repl_proxy] QEMU not connected yet, please wait...\r\n".encode())
        except OSError:
            pass
    t_user_to_qemu = threading.Thread(
        target=pipe_user_to_qemu, args=(user_sock,), daemon=True
    )
    t_qemu_to_user = threading.Thread(
        target=pipe_qemu_to_user, args=(user_sock,), daemon=True
    )
    t_user_to_qemu.start()
    t_qemu_to_user.start()
    t_user_to_qemu.join()
    t_qemu_to_user.join()
    try:
        user_sock.close()
    except OSError:
        pass
    log("用户断开（QEMU 侧连接保持，可随时重连）")


def start_user_listener():
    ls = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
    ls.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    ls.bind((USER_HOST, USER_PORT))
    ls.listen(1)
    log(f"用户入口已就绪 {USER_HOST}:{USER_PORT}（nc localhost {USER_PORT} 进入 REPL）")
    while True:
        try:
            conn, _ = ls.accept()
        except OSError:
            break
        threading.Thread(target=handle_user, args=(conn,), daemon=True).start()


def main():
    signal.signal(signal.SIGINT, lambda *a: sys.exit(0))
    signal.signal(signal.SIGTERM, lambda *a: sys.exit(0))
    threading.Thread(target=start_qemu_listener, daemon=True).start()
    start_user_listener()


if __name__ == "__main__":
    main()
