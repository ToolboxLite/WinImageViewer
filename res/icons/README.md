# 界面图标

工具、翻页、缩放和下拉箭头使用 Microsoft **Segoe MDL2 Assets**，与 Windows 10 及更高版本一同提供。程序调用系统字体，不复制或分发微软字体文件。马赛克图标为 20 DIP 的 4 × 4 深浅像素方块，随主题和选中状态变色。

微软官方图标目录及使用说明见 [Segoe MDL2 Assets icons](https://learn.microsoft.com/windows/apps/design/style/segoe-ui-symbol-font)。

| 用途 | 官方名称 | 码位 |
| --- | --- | --- |
| 剪裁 | Crop | E7A8 |
| 旋转 | Rotate | E7AD |
| 标注 | Edit | E70F |
| 撤销 | Undo | E7A7 |
| 重做 | Redo | E7A6 |
| 上一张 | ChevronLeft | E76B |
| 下一张 | ChevronRight | E76C |
| 下拉箭头 | ChevronDown | E70D |
| 放大 | ZoomIn | E8A3 |
| 缩小 | ZoomOut | E71F |
| 适应窗口 | FitPage | E9A6 |
| 打开 | OpenFile | E8B7 |
| 确认 | CheckMark | E73E |

字体图标映射集中在 `src/icons.h`。工具图标为 20 DIP，底部控件为 18 DIP，下拉箭头为 12 DIP。按钮统一采用圆角、主题对应的中性悬停背景、蓝色选中背景及蓝色选中图标。亮色、暗色主题跟随 Windows 的应用模式切换，配色集中在 `src/theme.c`。悬停提示保留中文名称与快捷键。文字、比例和像素值使用界面字体。
