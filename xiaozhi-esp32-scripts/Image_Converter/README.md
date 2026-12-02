# LVGL图片转换工具  

这个目录包含两个用于处理和转换图片为LVGL格式的Python脚本：

## 1. LVGLImage (LVGLImage.py)

引用自LVGL[官方repo](https://github.com/lvgl/lvgl)的转换脚本[LVGLImage.py](https://github.com/lvgl/lvgl/blob/master/scripts/LVGLImage.py)  

## 2. 命令行批量转换 (pngs2bin.py)

一键读取 `images/` 下的**所有静态图片**（PNG / JPEG / BMP / GIF / WebP / TIFF 等），转换为带 LVGL 图像头的 `.bin` 文件输出到 `output/`。

```bash
# 默认：转换 images/ 下所有图片（缩放 466x466，RGB565，RLE 压缩）
python pngs2bin.py

# 自定义颜色格式 / 尺寸 / 压缩
python pngs2bin.py --cf RGB565 --size 466x466 --compress RLE

# 自定义输入 / 输出目录
python pngs2bin.py --input my_icons --output build
```

生成的 `.bin` 可直接被 `esp_emote_assets` 的 `process_board_icon_collection` 收集（仅收集 `.bin` / `listen.eaf`）。

> 注意：非 PNG 格式（如 JPEG）会先用 Pillow 解码并（按需缩放后）转成临时 PNG，再走 LVGL 转换流程；需要 `Pillow` 依赖（见 `requirements.txt`）。

## 3. LVGL图片转换工具（图形界面） (lvgl_tools_gui.py)

调用`LVGLImage.py`，将图片批量转换为LVGL图片格式  
可用于修改小智的默认表情，具体修改教程[在这里](https://www.bilibili.com/video/BV12FQkYeEJ3/)

### 特性

- 图形化操作，界面更友好
- 支持批量转换图片（含 PNG/JPEG/BMP/GIF 等）
- 自动识别图片格式并选择最佳的颜色格式转换
- 多分辨率支持

### 使用方法

激活环境虚拟环境
```bash
# 激活当前环境
conda activate esp
```

安装依赖
```bash
pip install -r requirements.txt
```

运行转换工具

```bash
# 激活环境
conda activate esp
# 运行
python lvgl_tools_gui.py
```
