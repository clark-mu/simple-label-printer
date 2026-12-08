# SimpleLabel（库房标签打印）

[English](README.md) | [简体中文](README.zh-CN.md)

SimpleLabel 是一个原生 Win32 + GDI 的标签设计与 EAN-13 打印工具，支持
**Windows 7 SP1 及以上（x86）**。发布物是单个静态 exe，不依赖 Python、.NET、
Java 或其他运行时。界面支持运行时切换 **简体中文 / English**，也可以通过 JSON
语言包扩展其他语言。

## 功能

- **mm 物理尺寸画布**：按系统 DPI（100% / 125% / 150%）等比缩放。
- **文本元素**：添加、选中、拖拽、删除；系统字体、4–144 pt、下划线、
  左/中/右对齐、中英文、超长自动缩小。
- **EAN-13 条码**：12 位自动补校验位、13 位校验位校验、模块宽度/高度/位置、
  静区与保护条、13 位可读数字、小标签扫描警告。
- **标签尺寸与预设**：内置 `30x10`、`40x20`、`50x30`、`60x40`，支持保存/
  替换/删除自定义预设（`presets.json`）。
- **模板**：`.lbljson` 保存/打开、原子写、默认启动模板、未保存修改提示。
- **打印**：枚举本机/连接打印机、纸张表单/自定义/当前设置、纵向/横向、
  X/Y 偏移校准、份数、后台打印与进度/取消、打印测试标签、物理纸张校验。
- **中英文界面**：默认跟随 Windows 显示语言；Language 菜单即时切换；选择
  持久化到 `settings.json`；支持 `--lang` 会话覆盖；可通过外置
  `lang/*.json` 添加社区语言。
- **离线**：无遥测、无网络访问。

## 系统要求

- Windows 7 SP1、Windows 8.1、Windows 10 或 Windows 11（x86 构建，
  x64 系统通过 WOW64 运行）。
- 无需安装运行时；发布物为静态单 exe。

## 下载

从 [Releases](../../releases) 下载压缩包，解压后运行 `SimpleLabel.exe`。
`lang/` 目录是可选的（内置语言包已嵌入 exe）。若 exe 同目录是实际可写的数据
目录，该目录下的 `lang/` 会覆盖内置包；否则请把外置包放到
`%APPDATA%\SimpleLabel\lang\`。

## 构建

### Linux 交叉编译（主链路）

需要 `i686-w64-mingw32-g++-win32`（已用 GCC 13 验证）、`windres`、`objdump`
以及本机 `g++` 跑单测。Ubuntu 示例：

```bash
sudo apt-get install g++-mingw-w64-i686-win32 binutils-mingw-w64-i686
MINGW_PREFIX=/usr ./build.sh all
```

`build.sh` 默认工具链路径是 `/home/ubuntu/toolchains/linux-mingw/usr`，可用
`MINGW_PREFIX` 覆盖。

| 命令 | 结果 |
|---|---|
| `./build.sh test` | Linux 原生单测 |
| `./build.sh win` | `dist/SimpleLabel.exe`、`dist/presets.json`、`dist/lang/` |
| `./build.sh all` | 单测 + Windows 构建 + Win7 导入检查 |
| `./build.sh clean` | 清理 `build/` |

Windows 构建会把 `lang/en.json`、`lang/zh-CN.json` 以 RCDATA 编进 exe，并运行
`tools/check-win7-imports.sh` 拒绝 Win7 不支持的导入。

### Windows / MSYS2（可选）

`build.sh` 面向 Linux 交叉工具链（`*-win32` 后缀的二进制和
`$MINGW_PREFIX/i686-w64-mingw32/include`）。在 MSYS2 中需按实际 MinGW-w64
安装设置 `CXX32`、`WINDRES`、`OBJDUMP`、`MINGW_PREFIX`，再执行
`./build.sh win`。MSVC 不是主构建路径；发布构建由 Linux 交叉编译产生。

### 无打印机生成样例

```bash
SimpleLabel.exe --render-sample sample.bmp
```

输出 203 dpi 的 BMP（文字 + EAN-13），方便扫码枪验收。

## 用法

- 工具栏：新建 / 打开 / 保存；添加文本 / 添加条码 / 删除；尺寸；打印；
  `+` / `−` 缩放。Ctrl+滚轮缩放，放大后中键拖动平移。
- 属性面板：编辑文本内容、字体、字号、下划线、对齐、X/Y、宽。EAN-13 元素
  可编辑数字、宽、高、X/Y，并显示模块宽度与扫描警告。
- EAN-13：输入 12 位自动计算校验位，输入 13 位校验；空/非法值阻止打印；
  小标签会显示扫描警告。
- 打印：**文件 → 打印设置…** 选择打印机、纸张、方向、偏移（-10..10mm）和
  份数（1..999）；**打印测试标签** 用于校准；**文件 → 打印…** 打印当前标签。
- 语言：**Language / 语言** 菜单即时切换；**跟随系统** 使用 Windows 显示语言；
  选择写入 `settings.json`。
- 命令行：`--lang en`、`--lang zh-CN`、`--lang auto` 仅覆盖本次会话，不写入设置。

## 多语言

内置语言包：

- `en` — English
- `zh-CN` — 简体中文

外置语言包放在数据目录的 `lang/` 下（exe 同目录可写时优先，否则
`%APPDATA%\SimpleLabel\lang\`）。同 `code` 的外置包覆盖内置包；缺 key 时回退
内嵌同语言包，再回退内嵌英文。

JSON schema、key 规范、占位符、自动检测规则和“添加语言”步骤见
[docs/LANGUAGES.md](docs/LANGUAGES.md)。

MessageBox 按钮、通用文件对话框框架、打印机驱动首选项界面由 Windows/驱动
按系统语言绘制，不受应用语言包控制。

## 数据文件

程序优先使用 exe 同目录作为数据目录；若不可写（如 `C:\Program Files`），回退
`%APPDATA%\SimpleLabel\`：

| 文件 | 用途 |
|---|---|
| `presets.json` | 标签尺寸预设 |
| `config.json` | 打印机、纸张模式/表单、方向、偏移、份数 |
| `settings.json` | 语言（`auto` 或语言 code） |
| `default.lbljson` | 可选的启动模板 |
| `simple_label.log` | 启动/错误日志（超过 1MB 轮转为 `.old`） |
| `lang/*.json` | 可选的外置语言包 |

模板（`.lbljson`）与样例 BMP 可保存到任意可写目录。

## 打印说明与限制

- 打印前会校验物理纸张尺寸；纸张小于标签或比标签大出过多会被阻止，请在
  打印设置/打印机首选项中修正。
- 热敏标签纸常含左右空白边（如 30mm 标签实测 32.5mm）；程序允许这种纸张，
  用 X/Y 偏移校准。
- 横向打印依赖驱动对 `DEVMODE` 的解释；异常时改用纵向或在打印机首选项中
  设置表单。
- 打印 DC 优先走 `WINSPOOL`，再回退到打印机名/当前设置；诊断写入
  `simple_label.log`。
- 800×600 配 125% 显示缩放时按钮条可能超出可用宽度；建议 ≥1024×768。
- Windows 7 SP1 打印必须在真机验收；Linux 构建机无法执行 GDI 打印。

## 测试

```bash
./build.sh test   # Linux 原生单测，含语言包一致性与源码审计
./build.sh all    # 单测 + 交叉编译 + Win7 导入检查
```

Windows 手工验收（中英文、DPI、对话框、打印、Win7 SP1）见
[docs/TESTING.md](docs/TESTING.md)。

## 贡献

欢迎 bug 报告、打印机兼容性反馈、翻译和 PR。请阅读
[CONTRIBUTING.md](CONTRIBUTING.md) 与 [docs/LANGUAGES.md](docs/LANGUAGES.md)。

请保持项目约束：C++17、原生 Win32/GDI、静态 32 位单 exe、Windows 7 SP1
兼容、不引入新的运行时依赖。

## 许可证

MIT，见 [LICENSE](LICENSE)。

第三方：[cJSON](https://github.com/DaveGamble/cJSON)（MIT），位于
`third_party/cJSON/`。

## 变更记录

见 [CHANGELOG.md](CHANGELOG.md)。
