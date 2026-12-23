# WinImageViewer

纯 C 编写的 Windows 图片查看与编辑工具，使用原生 Win32、GDI+ 和 WIC，图片只在本机处理。

## 功能

- 查看 PNG、JPEG、BMP、GIF、TIFF、WebP，可按文件名顺序浏览同目录图片。
- 缩放、平移、旋转、剪裁、调整分辨率。
- 画笔、直线、矩形、椭圆标注和马赛克，支持撤销和重做。
- 格式转换，以及可调质量的 JPEG 压缩。
- 界面跟随 Windows 亮色、暗色主题。

## 下载

在 [Releases](https://github.com/ToolboxLite/WinImageViewer/releases) 下载 `WinImageViewer-<版本>-windows-x64-setup.exe`。支持 Windows 10 / 11 x64，不需要管理员权限，安装时自动关联支持的图片格式。版本变更见 [CHANGELOG.md](CHANGELOG.md)。

## 快捷键

| 快捷键 | 操作 |
| --- | --- |
| Ctrl+O / Ctrl+S | 打开 / 另存为 |
| Ctrl+Shift+S | 导出 / 格式转换 |
| Ctrl+Z / Ctrl+Y | 撤销 / 重做 |
| ← → | 上一张 / 下一张 |
| + − / 滚轮 | 放大 / 缩小 |
| 0 / 1 | 适应窗口 / 实际像素 |
| R / Shift+R | 向右 / 向左旋转 90° |
| F1 | 帮助 |

## 限制

- WebP 需要系统安装「WebP 图像扩展」，暂不支持导出 WebP。
- GIF 动画、多页 TIFF 和动画 WebP 只加载第一帧。
- 导出不保留 EXIF、ICC 等元数据。
- 发布文件未做数字签名，SmartScreen 可能提示未知发布者。

## 构建

见 [ToolboxLite 统一构建文档](https://github.com/ToolboxLite/WinToolboxLite/blob/main/BUILD.md)。
