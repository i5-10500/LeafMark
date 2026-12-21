# LeafMark

由 **Codex 编写** 的轻量级 Windows Markdown 编辑器。使用 C++17 和 Win32，内置 Scintilla 与 MD4C。单窗口、多标签，没有工作区。适用于 Windows 10 / 11 x64。

[下载最新的 LeafMark.exe](https://github.com/i5-10500/LeafMark/releases/latest/download/LeafMark.exe) 后直接运行，也可将多个 Markdown 文件拖入窗口。无需安装额外运行时。发行文件未进行数字签名。

| 紫黑主题 · 源码与问题栏 | 浅色主题 · 阅读与错误恢复 |
| --- | --- |
| ![深色源码](docs/dark.png) | ![浅色预览](docs/light.png) |

| 紫黑主题 · 保存提示 | 浅色主题 · 保存提示 |
| --- | --- |
| ![紫黑保存提示](docs/nightConfirm.png) | ![浅色保存提示](docs/dayConfirm.png) |

菜单、主题切换列表、应用提示和保存确认随主题变化。菜单支持方向键、Enter 和 Esc。打开和另存为的文件选择器由 Windows 提供。

## 使用

- 按 **F6** 切换源码与只读预览。阅读时可复制、查找、缩放。
- 在 **查看 → 主题** 选择浅色、深色或跟随系统。默认跟随系统。偏好存放在当前用户的 `HKCU\Software\LeafMark` 下。
- 点击左下角问题数或按 **Ctrl+Shift+M** 展开和收起问题栏。单击问题跳到对应源码行。检查覆盖标题级别、标题空格、单个行尾空格、部分不完整链接和围栏代码块。最多显示 1000 条提示。
- **Ctrl+O** 支持多选。**Ctrl+N** 新建，**Ctrl+Tab** 切换，**Ctrl+W** 或中键关闭标签。右上角下拉菜单列出所有标签。
- **Ctrl+S** 保存，**Ctrl+Shift+S** 另存为。**Ctrl+F** 查找，**F3** / **Shift+F3** 切换匹配项。**Ctrl+B**、**Ctrl+I** 包裹粗体、斜体标记。
- 支持 UTF-8 和 UTF-8 BOM，保留已有换行符。单文件上限 128 MiB。超过 2 MiB 时默认关闭源码自动换行，可从“查看”重新开启。

## 预览和容错

预览支持标题、列表、任务、引用、强调、代码和链接文字。图片显示替代文字，表格使用文本分隔，链接不跳转。原始 HTML 按文本处理，不执行脚本或下载外部资源。

遇到疑似缺少结束标记的代码块，预览尝试从后续标题、空行后的段落或行数边界恢复。解析器返回错误时会拆分片段重试，失败的片段显示原文。所有处理仅作用于预览副本。Markdown 存在歧义，尤其是嵌套围栏及代码中的标题示例，恢复位置和提示可能不准确。

编辑器保留每个标签自己的撤销历史。检查和渲染在后台运行，过时结果会丢弃。最近一次预览可复用。大文件仍会占用与文本长度相关的内存。

## 从源码构建

使用 Windows PowerShell 7、Git、curl、tar 和 MinGW-w64 x64（含 g++、gcc、windres、mingw32-make，支持 POSIX 线程）。从项目目录执行以下命令。

```powershell
./build.ps1
./tests/run.ps1
./outputs/LeafMark.exe
```

首次构建会下载 Scintilla 4.4.6 和 MD4C 0.5.2 并校验版本。依赖及中间文件保存在 `tmp/`。最终产物是 `outputs/LeafMark.exe`。第三方许可见 [NOTICE.txt](NOTICE.txt)，同时嵌入 EXE 资源。

测试覆盖缺损和完整围栏、混合标记、坏链接、空行、中文及 960 万字节的合成文档。性能输出只统计检查和渲染数据生成时间，不包含界面绘制。
