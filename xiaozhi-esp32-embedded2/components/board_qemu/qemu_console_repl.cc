// QEMU 虚拟板：交互式控制台 REPL 实现（REQ-3~REQ-7，specs/qemu）。
//
// 命令分两类：
//   ① 板级诊断/语义命令（板级自持，不依赖应用服务）：version / heap / tasks / restart（REQ-4）；
//      wake / screen / power / skip / ok / prov —— 经板级归一回调翻成 framework::Board::EventId
//      后广播（REQ-5）；
//   ② 应用 REPL 命令：由各应用经 board_qemu::ReplExtension 注册（say → 小智应用、human → 数字人
//      应用 ……），board 用 qemu 时由 StartConsoleRepl 统一挂载（REQ：应用命令归位）。
// help 由 esp_console_register_help_command() 提供（REQ-3）。

#include "qemu_console_repl.h"
#include "task_launcher.h"  // 统一任务创建门面（F-9：qemu_repl 经 Launch，kInternalFirst 原值平移）

#include <cstdarg>
#include <cstdio>
#include <cstdlib>  // calloc / free（自写读行的行缓冲）
#include <cstring>
#include <vector>

#include "linenoise.h"  // 自写 REPL 循环直接读行（绕过 esp_console 的 isspace 中文分词）
#include "config.h"

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include <esp_console.h>
#include <esp_err.h>

// ── 注册表与辅助（始终编译：board_qemu 参与构建即提供，应用可在 Init 时注册）────────
// 放在 #ifdef 之外：即使 CONFIG_BOARD_QEMU_CONSOLE_REPL 未启用，应用仍可安全调用注册函数
//（仅作记录，StartConsoleRepl 空实现不会遍历），避免 main 链接失败。

namespace board_qemu {

// 应用 REPL 扩展注册表（main → board_qemu，依赖方向合法）。
static std::vector<ReplExtension*>& ReplRegistry() {
    static std::vector<ReplExtension*> registry;
    return registry;
}

void RegisterReplExtension(ReplExtension* ext) {
    if (ext != nullptr) {
        ReplRegistry().push_back(ext);
    }
}

size_t ReplExtensionCount() { return ReplRegistry().size(); }

ReplExtension* GetReplExtension(size_t i) {
    auto& r = ReplRegistry();
    return (i < r.size()) ? r[i] : nullptr;
}

// 解析「前缀命令 + 原样文本」：line 须以 prefix 开头（prefix 不含空白），其后紧跟 ASCII/全角
// 空白则剥离，返回指向 line 内部的原样文本（UTF-8 原样）；不匹配返回 nullptr。
// 供扩展 HandleRawLine 复用（say / human 共用 UTF-8 解析纪律，design D-9）。
const char* MatchReplPrefix(const char* line, const char* prefix) {
    if (line == nullptr || prefix == nullptr) return nullptr;
    const size_t plen = std::strlen(prefix);
    if (std::strncmp(line, prefix, plen) != 0) return nullptr;
    // 前缀后须紧跟：行尾 / ASCII 空白 / 全角空格 U+3000（UTF-8 E3 80 80）。
    const unsigned char a = static_cast<unsigned char>(line[plen]);
    const bool fullwidth =
        (a == 0xE3 && static_cast<unsigned char>(line[plen + 1]) == 0x80 &&
         static_cast<unsigned char>(line[plen + 2]) == 0x80);
    if (line[plen] != '\0' && line[plen] != ' ' && line[plen] != '\t' && !fullwidth) {
        return nullptr;
    }
    const char* p = line + plen;
    // 剥离后续 ASCII/全角空白，剩余即原样文本。
    while (*p == ' ' || *p == '\t' ||
           (static_cast<unsigned char>(p[0]) == 0xE3 && static_cast<unsigned char>(p[1]) == 0x80 &&
            static_cast<unsigned char>(p[2]) == 0x80)) {
        if (*p == ' ' || *p == '\t') {
            ++p;
        } else {
            p += 3;
        }
    }
    return p;
}

// REPL 输出出口（供扩展回显；StartConsoleRepl 启动后注册为 ReplWrite）。
static ReplOutputFn g_repl_output = nullptr;
void SetReplOutputSink(ReplOutputFn fn) { g_repl_output = fn; }
void ReplOutput(const char* s) {
    if (g_repl_output != nullptr && s != nullptr && *s != '\0') {
        g_repl_output(s);
    }
}

}  // namespace board_qemu

// ── 以下为 REPL 真正实现（CONFIG_BOARD_QEMU_CONSOLE_REPL）──────────────────────────

#ifdef CONFIG_BOARD_QEMU_CONSOLE_REPL

#include <esp_app_desc.h>
#include <esp_chip_info.h>
#include <esp_heap_caps.h>
#include <esp_log.h>
#include "sdkconfig.h"  // CONFIG_ESP_CONSOLE_UART_NUM：默认 console UART（monitor 窗口所在）
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include "driver/uart.h"
#include "driver/uart_vfs.h"  // uart_vfs_dev_use_driver：把默认 stdout 拨回 console(UART0)

// picolibc（且开 NEWLIB 兼容）下，linenoise 通过 thread-local `tls_stdin/tls_stdout` 读写，而这两个
// TLS 由 console 组件私有头（console_stdio_private.h）声明、公开头不暴露。直接引用该 C 链接 TLS 符号，
// 把本任务 REPL 重定向到控制台 UART1；否则 linenoise 仍读默认 console(UART0) → 不停打印 prompt 空转。
// 关键：声明必须放在任何 namespace 之外（配 extern "C"），否则会被 C++ mangling 成 board_qemu 内部符号，
// 链接时找不到 console 组件真正导出的 C 符号 `tls_stdin`。
#if CONFIG_LIBC_PICOLIBC
extern "C" __thread FILE* tls_stdin;
extern "C" __thread FILE* tls_stdout;
#endif

namespace board_qemu {
namespace {

constexpr char TAG[] = "QemuRepl";

// 板级注入的归一回调（StartConsoleRepl 时设置）。
void* g_ctx = nullptr;
ConsoleCommandHandler g_handler = nullptr;
bool g_started = false;

// ── 输出：直写 REPL 所在 UART1（QEMU-ISSUE-7）─────────────────────────────────
// 不能用 printf：IDF v6 日志/stdio 已走 esp_stdio，REPL 任务内的 stdout 重定向
// （esp_console_common.c）在 picolibc 路径下仅在 repl_com->_stdin 非空时生效；
// 本工程 CONFIG_LIBC_PICOLIBC=y 且该指针为空 → 走 linenoise_init_with_global_stdio()，
// stdout 仍是默认 console（UART0 日志口），命令输出在 `telnet 5557` 里不可见。
// 故命令输出一律直写 REPL 的 UART，保证 REPL 会话内可见（REQ-3）。
// 业务命令回显出口 ReplWrite() 在 board_qemu 命名空间（匿名外）提供，供板内命令 func 调用。
int ReplPrintf(const char* fmt, ...) __attribute__((format(printf, 1, 2)));
int ReplPrintf(const char* fmt, ...) {
    char buf[256];
    va_list ap;
    va_start(ap, fmt);
    const int n = vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    if (n > 0) {
        const size_t len =
            (n < static_cast<int>(sizeof(buf))) ? static_cast<size_t>(n) : sizeof(buf) - 1;
        uart_write_bytes(static_cast<uart_port_t>(BOARD_CONSOLE_UART_NUM), buf, len);
    }
    return n;
}

// ── 诊断命令（REQ-4）──────────────────────────────────────────────────────────

int CmdVersion(int argc, char** argv) {
    (void)argc;
    (void)argv;
    esp_chip_info_t info;
    esp_chip_info(&info);
    const char* model = info.model == CHIP_ESP32S3   ? "ESP32-S3"
                        : info.model == CHIP_ESP32    ? "ESP32"
                        : info.model == CHIP_ESP32C3  ? "ESP32-C3"
                                                      : "unknown";
    ReplPrintf("xiaozhi %s | %s rev %d | %d cores | %s%s | free heap %lu\n",
               esp_app_get_description()->version, model, info.revision, info.cores,
               info.features & CHIP_FEATURE_WIFI_BGN ? "WiFi " : "",
               info.features & CHIP_FEATURE_BLE ? "BLE" : "",
               static_cast<unsigned long>(esp_get_free_heap_size()));
    return 0;
}

int CmdHeap(int argc, char** argv) {
    (void)argc;
    (void)argv;
    ReplPrintf("free heap:        %lu bytes\n",
               static_cast<unsigned long>(esp_get_free_heap_size()));
    ReplPrintf("min free heap:    %lu bytes\n",
               static_cast<unsigned long>(esp_get_minimum_free_heap_size()));
    ReplPrintf("largest free blk: %lu bytes\n",
               static_cast<unsigned long>(heap_caps_get_largest_free_block(MALLOC_CAP_DEFAULT)));
    return 0;
}

int CmdTasks(int argc, char** argv) {
    (void)argc;
    (void)argv;
    const uint32_t count = uxTaskGetNumberOfTasks();
    ReplPrintf("number of tasks: %lu\n", static_cast<unsigned long>(count));
    // 每个任务条目约 40 字节，按 48 字节/任务留足余量。
    char* buf = static_cast<char*>(malloc(count * 48 + 16));
    if (buf == nullptr) {
        ReplWrite("out of memory\n");
        return 1;
    }
    vTaskList(buf);
    ReplWrite(buf);
    ReplWrite("\n");
    free(buf);
    return 0;
}

int CmdRestart(int argc, char** argv) {
    (void)argc;
    (void)argv;
    ReplWrite("restarting...\n");
    esp_restart();
    return 0;
}

// ── 语义输入命令（REQ-5）──────────────────────────────────────────────────────
// 六条命令共用同一回调，按 argv[0] 走板级既有 ConsoleCommandToEvent() 归一表：
// wake / screen / power / skip / ok / prov。未知命令须给出可辨识失败，不得静默。

int CmdInput(int argc, char** argv) {
    if (argc < 1 || g_handler == nullptr) {
        return 1;
    }
    const esp_err_t err = g_handler(g_ctx, argv[0]);
    if (err != ESP_OK) {
        ReplPrintf("unknown input command: %s\n", argv[0]);
        return 1;
    }
    // 成功回显：语义事件已投递（REQ-5 可观测；上层状态变化见串口日志）。
    ReplPrintf("%s: 板级语义事件已投递\n", argv[0]);
    return 0;
}

const esp_console_cmd_t kCommands[] = {
    {
        .command = "version",
        .help = "打印固件版本 / 芯片信息 / 空闲堆",
        .hint = nullptr,
        .func = &CmdVersion,
        .argtable = nullptr,
        .func_w_context = nullptr,
        .context = nullptr,
    },
    {
        .command = "heap",
        .help = "打印当前 / 最小 / 最大空闲堆",
        .hint = nullptr,
        .func = &CmdHeap,
        .argtable = nullptr,
        .func_w_context = nullptr,
        .context = nullptr,
    },
    {
        .command = "tasks",
        .help = "打印当前运行的任务列表",
        .hint = nullptr,
        .func = &CmdTasks,
        .argtable = nullptr,
        .func_w_context = nullptr,
        .context = nullptr,
    },
    {
        .command = "restart",
        .help = "软重启设备",
        .hint = nullptr,
        .func = &CmdRestart,
        .argtable = nullptr,
        .func_w_context = nullptr,
        .context = nullptr,
    },
    {
        .command = "wake",
        .help = "语义输入：唤起聆听（归一为板级事件）",
        .hint = nullptr,
        .func = &CmdInput,
        .argtable = nullptr,
        .func_w_context = nullptr,
        .context = nullptr,
    },
    {
        .command = "screen",
        .help = "语义输入：熄屏 / 亮屏切换",
        .hint = nullptr,
        .func = &CmdInput,
        .argtable = nullptr,
        .func_w_context = nullptr,
        .context = nullptr,
    },
    {
        .command = "power",
        .help = "语义输入：关机意图",
        .hint = nullptr,
        .func = &CmdInput,
        .argtable = nullptr,
        .func_w_context = nullptr,
        .context = nullptr,
    },
    {
        .command = "skip",
        .help = "语义输入：跳过（配网 / 绑定界面）",
        .hint = nullptr,
        .func = &CmdInput,
        .argtable = nullptr,
        .func_w_context = nullptr,
        .context = nullptr,
    },
    {
        .command = "ok",
        .help = "语义输入：确认（配网 / 绑定界面）",
        .hint = nullptr,
        .func = &CmdInput,
        .argtable = nullptr,
        .func_w_context = nullptr,
        .context = nullptr,
    },
    {
        .command = "prov",
        .help = "语义输入：手动进入配网",
        .hint = nullptr,
        .func = &CmdInput,
        .argtable = nullptr,
        .func_w_context = nullptr,
        .context = nullptr,
    },
};

// 持久保存 REPL 配置，供 REPL 任务（QemuReplTask）使用（StartConsoleRepl 返回后任务仍运行）。
static esp_console_repl_config_t g_repl_config{};

// ── 自写读行（REQ-9 中文支持，design D-9）────────────────────────────────────
// 不能用 linenoise()：它在返回前对整个输入行调用 sanitize()（IDF
// components/console/linenoise/linenoise.c），后者用 isprint() 逐字节过滤 —— 本工程 C locale
// 下 UTF-8 中文的每个字节（0x80~0xFF，作 signed char 为负）判为不可打印被整段删除，
// `say 你好` 到手只剩 "say "，文本为空 ⇒ 上行静默丢弃（"say 英文可以、say 中文不行"）。
// 故改为直接从控制台 UART 的 FILE* 逐字节读取：**UTF-8 字节原样入行**（不经任何 ASCII 过滤），
// 只保留最小行编辑（退格 / Ctrl+C），行编辑的高级能力（方向键历史 / Tab 补全）让位于中文支持。
// 返回 heap 行缓冲（调用方用 linenoiseFree 释放）；行尚未读完而读到 EOF 时稍等续读。

// UTF-8 安全退格：一次回退一个完整字符（ASCII，或连跳续字节 0x80~0xBF 回到 UTF-8 首字节）。
void BackspaceUtf8(char* buf, size_t& len) {
    if (len == 0) return;
    size_t i = len - 1;
    while (i > 0 && (static_cast<unsigned char>(buf[i]) & 0xC0) == 0x80) {
        --i;  // 跳过 UTF-8 续字节
    }
    len = i;
    buf[len] = '\0';
}

char* ReadLine(FILE* in, FILE* out, const char* prompt) {
    if (in == nullptr) return nullptr;
    const size_t cap = (g_repl_config.max_cmdline_length > 0)
                           ? static_cast<size_t>(g_repl_config.max_cmdline_length)
                           : 256u;
    char* buf = static_cast<char*>(calloc(1, cap));
    if (buf == nullptr) return nullptr;
    if (out != nullptr && prompt != nullptr) {
        fputs(prompt, out);
        fflush(out);
    }
    size_t len = 0;
    while (true) {
        const int c = fgetc(in);
        if (c == EOF) {
            // 输入后端暂无数据：等一拍续读（保留已输入内容），避免非阻塞读把行截断丢弃。
            vTaskDelay(pdMS_TO_TICKS(10));
            continue;
        }
        if (c == '\r' || c == '\n') {
            if (out != nullptr) {
                fputc('\n', out);
                fflush(out);
            }
            break;
        }
        if (c == '\b' || c == 0x7f) {  // 退格 / Delete
            BackspaceUtf8(buf, len);
            if (out != nullptr) {
                fputs("\b \b", out);
                fflush(out);
            }
            continue;
        }
        if (c == 0x03) {  // Ctrl+C：丢弃当前行
            len = 0;
            buf[0] = '\0';
            if (out != nullptr) {
                fputs("^C\n", out);
                fflush(out);
            }
            break;
        }
        if (c == 0x1b) {  // ESC：整条转义序列（方向键 / Home / Delete…）吞掉，不入库
            for (int i = 0; i < 8; ++i) {
                const int n = fgetc(in);
                if (n == EOF) break;
                if (n >= 0x40 && n <= 0x7e) break;  // 序列终止字节（如 '[A' 的 'A'）
            }
            continue;
        }
        if (c < 0x20) continue;               // 其余控制字符忽略
        if (len + 1 >= cap) continue;         // 超长：丢弃后续字节（保底不越界）
        buf[len++] = static_cast<char>(c);    // UTF-8 字节原样入行（中文不被过滤）
        buf[len] = '\0';
        if (out != nullptr) {
            fputc(c, out);
            fflush(out);
        }
    }
    return buf;
}

// 自有 REPL 任务：单实例读控制台 UART 并跑 linenoise 循环（绕过 esp_console 黑盒
// esp_console_repl_task，以支持 say/human 等应用命令的中文特判）。与 esp_console_new_repl_uart 内置的
// 任务二选一：这里不调 esp_console_start_repl 唤醒内置任务，避免两个任务抢同一 UART 输入导致空转刷 prompt。
static void QemuReplTask(void* /*arg*/) {
    // 重设本任务 stdin/stdout 到控制台 UART：否则 linenoise 会读默认 console（UART0）而无输入，
    // 表现为无限打印 prompt 空转（仿 esp_console_repl_task 的 stdio 重设逻辑）。
    char path[16];
    snprintf(path, sizeof(path), "/dev/uart/%d", BOARD_CONSOLE_UART_NUM);
    FILE* uart_in = fopen(path, "r");
    FILE* uart_out = fopen(path, "w");
    setvbuf(uart_in, NULL, _IONBF, 0);
#if CONFIG_LIBC_PICOLIBC
    // picolibc 下 stdin/stdout/stderr 是**进程级全局符号**（log 组件 vprintf→stdout 也走它），
    // 任何任务对其赋值都会全局生效——曾在 REPL 任务里 `stdout = uart_out` 把全局 stdout 指到
    // UART1，导致 REPL 就绪后所有任务的系统日志全部混进 REPL 窗口（实证：UART0 停更、UART1 刷日志）。
    // 因此这里只设本任务 TLS（linenoise / esp_console_run 的读写经 tls_stdin/tls_stdout 落到
    // UART1），绝不触碰全局 stdout/stderr；本任务的回显一律用 ReplPrintf() 直写 UART1。
    tls_stdin = uart_in;
    tls_stdout = uart_out;
#else
    // 非 picolibc：按原逻辑重设本会话 stdio 到 UART1（本工程实际恒为 picolibc，仅兜底）。
    stdin = uart_in;
    stdout = uart_out;
    stderr = uart_out;
#endif

    linenoiseSetMaxLineLen(g_repl_config.max_cmdline_length);
    ReplPrintf("\r\nType 'help' to get the list of commands.\r\n");
    while (true) {
        // 自写读行（非 linenoise）：绕开其 sanitize() 的 isprint 过滤，UTF-8 中文原样入行（D-9）。
        char* line = ReadLine(uart_in, uart_out, g_repl_config.prompt);
        if (line == nullptr) {
            // 输入后端断开时避免空转（仿 esp_console_repl_task）
            vTaskDelay(pdMS_TO_TICKS(10));
            continue;
        }
        linenoiseHistoryAdd(line);
        // 先交各应用扩展处理「整行原始 UTF-8 文本」命令（say / human 等，绕过 esp_console 中文分词）。
        // 应用命令归位（REQ：应用命令归位）：各应用经 ReplExtension 注册，此处统一分发。
        bool consumed = false;
        for (size_t i = 0; i < board_qemu::ReplExtensionCount(); ++i) {
            board_qemu::ReplExtension* ext = board_qemu::GetReplExtension(i);
            if (ext != nullptr && ext->HandleRawLine(line)) {
                consumed = true;
                break;
            }
        }
        if (!consumed) {
            int ret = 0;
            esp_err_t err = esp_console_run(line, &ret);
            if (err == ESP_ERR_NOT_FOUND) {
                ReplPrintf("Unrecognized command\n");
            } else if (err == ESP_OK && ret != ESP_OK) {
                ReplPrintf("Command returned non-zero error code: 0x%x (%s)\n", ret, esp_err_to_name(ret));
            } else if (err != ESP_OK && err != ESP_ERR_INVALID_ARG) {
                ReplPrintf("Internal error: %s\n", esp_err_to_name(err));
            }
        }
        linenoiseFree(line);
    }
}

}  // namespace

// 业务命令回显出口（REQ-9）：直写 REPL 会话 UART1，保证 REPL 会话（telnet 5557）内可见。
// 诊断/语义命令在板级匿名命名空间内调用本函数；已注册应用扩展经 ReplOutput 间接调用本函数。
void ReplWrite(const char* s) {
    if (s == nullptr || *s == '\0') {
        return;
    }
    uart_write_bytes(static_cast<uart_port_t>(BOARD_CONSOLE_UART_NUM), s, std::strlen(s));
}

esp_err_t StartConsoleRepl(void* ctx, ConsoleCommandHandler handler) {
    if (g_started) {
        return ESP_ERR_INVALID_STATE;
    }

    // REPL 跑在 UART1：QEMU 的第 2 个 -serial（用户侧 tcp::5557）即 guest UART1，
    // chardev 直连寄存器，无需 GPIO 交叉（specs/qemu/design.md §1.3 / QEMU-ISSUE-5）。
    esp_console_dev_uart_config_t uart_config = {
        .channel = static_cast<uart_port_t>(BOARD_CONSOLE_UART_NUM),
        .baud_rate = BOARD_CONSOLE_UART_BAUD,
        .tx_gpio_num = BOARD_CONSOLE_UART_TX,
        .rx_gpio_num = BOARD_CONSOLE_UART_RX,
    };

    esp_console_repl_config_t repl_config = ESP_CONSOLE_REPL_CONFIG_DEFAULT();
    repl_config.prompt = "qemu> ";
    repl_config.max_cmdline_length = 256;

    esp_console_repl_t* repl = nullptr;
    esp_err_t err = esp_console_new_repl_uart(&uart_config, &repl_config, &repl);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "启动控制台 REPL 失败 (err=0x%x)", err);
        return err;
    }

    // 注意：esp_console_new_repl_uart 内部的 uart_vfs_dev_use_driver 只作用于 UART1 自己的
    // vfs 上下文（s_ctx[UART1]），并不会劫持 UART0 上的日志输出；UART0（monitor 日志口）的
    // vfs 默认即轮询模式（CONFIG_ESP_CONSOLE_UART_DEFAULT，UART0 驱动从未 install）。
    // 此处显式恢复 UART0 为 nonblocking（与启动默认一致）。绝不能对其调用 use_driver：
    // UART0 无驱动时所有日志写入都会在 uart_write_bytes 报 "uart driver error"，而打印该
    // 错误的日志本身又走同一路径，形成日志递归死循环——撑爆任务栈、踩坏 stdio 锁句柄
    //（xQueueSemaphoreTake assert），设备陷入崩溃重启循环（表现为无声、串口刷错误）。
    uart_vfs_dev_use_nonblocking(static_cast<uart_port_t>(CONFIG_ESP_CONSOLE_UART_NUM));

    g_ctx = ctx;
    g_handler = handler;
    g_repl_config = repl_config;  // 持久供 QemuReplTask 使用

    // ① 注册板级诊断/语义命令。
    for (const auto& cmd : kCommands) {
        const esp_err_t reg_err = esp_console_cmd_register(&cmd);
        if (reg_err != ESP_OK) {
            ESP_LOGW(TAG, "注册命令 %s 失败 (err=0x%x)", cmd.command, reg_err);
        }
    }
    // ② 挂载各应用注册的 REPL 扩展命令（help 占位 + 参数化命令）。
    //    应用命令归位（REQ：应用命令归位）：say / human 等由各应用经 ReplExtension 注册。
    for (size_t i = 0; i < board_qemu::ReplExtensionCount(); ++i) {
        board_qemu::ReplExtension* ext = board_qemu::GetReplExtension(i);
        if (ext == nullptr) continue;
        std::vector<board_qemu::ReplCommand> cmds;
        ext->GetCommands(cmds);
        for (const auto& c : cmds) {
            esp_console_cmd_t cmd{};
            cmd.command = c.command;
            cmd.help = c.help;
            cmd.func = c.func;
            cmd.argtable = nullptr;
            cmd.func_w_context = nullptr;
            cmd.context = nullptr;
            const esp_err_t reg_err = esp_console_cmd_register(&cmd);
            if (reg_err != ESP_OK) {
                ESP_LOGW(TAG, "注册应用命令 %s 失败 (err=0x%x)", c.command, reg_err);
            }
        }
    }
    esp_console_register_help_command();

    // 注册输出出口供扩展回显（REQ-9）。
    board_qemu::SetReplOutputSink(&ReplWrite);

    g_started = true;
    ESP_LOGI(TAG, "QEMU 控制台 REPL 已在 UART%d 就绪（输入 help 查看命令）",
             BOARD_CONSOLE_UART_NUM);

    // 不在此线程跑循环，也不调 esp_console_start_repl：它仅向 esp_console 内置任务发 notify 唤醒它，
    // 两个任务会抢同一 UART 输入导致空转刷 prompt。改为 spawn 自有 REPL 任务（QemuReplTask，含
    // 应用命令中文特判），单实例读控制台 UART。esp_console_new_repl_uart 内置的任务因未被唤醒而永久
    // 阻塞，不抢输入。
    // qemu_repl 经统一门面 Launch（kInternalFirst），原值平移（16384/优先级5/绑核0，F-9）
    framework::task::TaskSpec qemu_repl_spec{"qemu_repl", 16384, 5, 0,
        framework::task::TaskDomain::kInternalFirst, framework::task::TaskCriticality::kOptional};
    if (!framework::task::Launch(qemu_repl_spec, QemuReplTask, nullptr, nullptr)) {
        ESP_LOGE(TAG, "REPL 任务创建失败");
        return ESP_FAIL;
    }
    return ESP_OK;
}

esp_err_t RegisterConsoleCommand(const esp_console_cmd_t* cmd) {
    if (cmd == nullptr) {
        return ESP_ERR_INVALID_ARG;
    }
    // 须在 StartConsoleRepl 已启动 REPL 后调用（esp_console 要求命令在 start_repl 前就位）。
    // 业务命令（如 say）由板级在 Init 启动 REPL 后立即经此注册（REQ-6 / REQ-9）。
    return esp_console_cmd_register(cmd);
}

}  // namespace board_qemu

#else  // 未启用 CONFIG_BOARD_QEMU_CONSOLE_REPL：空实现，调用方无需 #ifdef。

namespace board_qemu {

esp_err_t StartConsoleRepl(void* ctx, ConsoleCommandHandler handler) {
    (void)ctx;
    (void)handler;
    return ESP_ERR_NOT_SUPPORTED;
}

esp_err_t RegisterConsoleCommand(const esp_console_cmd_t* cmd) {
    (void)cmd;
    return ESP_ERR_NOT_SUPPORTED;
}

void ReplWrite(const char* s) {
    (void)s;
}

}  // namespace board_qemu

#endif  // CONFIG_BOARD_QEMU_CONSOLE_REPL
