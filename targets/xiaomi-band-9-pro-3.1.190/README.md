# 小米手环 9 Pro 国行 · 3.1.190

这是 Corona 0.3.10（版本码 13）的 N67 独立测试构建。Canopus 将此目标标为 `static_test_abi`。普通图标和动态底图已有用户成功反馈。0.3.10 新增主题星期、日期和对应的排版。新版的 Mirage 界面、无线传输和实机显示仍待测试。

## 测试方法

1. 仅适配国行 `miwear.watch.n67cn` 的 `3.1.190`。在匹配的 Canopus 中安装并启用 `corona-0.3.10.canopus`，完整重启 Mirage 实例或手环。
2. 通过 AstroBox 的 Corona 资源管理导入新版 **罗德岛终端 · 9 Pro v0.10.1**，主题 ID 仍为 `ri_blue_n67`。从 0.3.9 升级也需要这一步。旧资源包缺少星期和日期的配置，仍会显示系统文字。
3. 打开手环端 Corona，确认主题位于「系统样式」上方，点「立即重载」。退出并重新打开应用列表，查看「万年历」。周五应显示亮蓝色的「周五」，白色区域内为当天的深灰色日期。跨天后日期和星期随系统更新。
4. 在混搭中把「动态日历」改为「系统样式」并重载，检查底图和文字是否一起恢复。其他图标应保持主题样式。重新选择「默认」并重载即可再次应用主题。

## 动态日历

万年历的底图为 `S:/system/image/launcher/calendar_icon.bin`，尺寸为 96 × 96。打包工具读取主题目录中的 `calendar.json`，将 112 像素原稿的坐标缩放到 96 像素并写入 `corona.json`。管理器根据底图最终选中的主题生成同一代的 `calendar.cfg`。只支持无月份、居中对齐的日期和星期文本，使用两种固定字号。日期默认为不补零的本地日号，支持 31 条自定义文案。星期从周一开始按顺序取 7 条文案。普通的 `calendar.rle` 与 `schedule.rle` 仍按图片规则加载。

| 罗德岛终端 | 设备字体 | 字号 | 相对中心纵向偏移 | 颜色 |
|---|---|---|---|---|
| 星期 | MiSans-Demibold | 16 px | −23 px | `#00B7FF` |
| 日期 | MiSans-Medium | 32 px | +9 px | `#1C2630` |

模块在 UI 线程清理底图缓存后，通过 LVGL 8 为万年历生成独立的内存图像。系统仍独立管理原生快照。启用主题排版时，现有的每秒定时器检查日期和万年历控件，跨天时更新文字，启动器重新创建控件时可复用同日图像。切换回系统主题时恢复原生快照。启动器刚打开或系统切换日期时，可能要等到下一次定时器回调才能看到主题文字。无排版配置的底图沿用系统日期与星期。

错误码 `-2154` 表示原生入口或快照结构检查失败，`-2155` 表示本地时间无效，`-2156` 表示未能生成或显示图像，`-2157` 表示布局不符合 9 Pro 的要求。渲染失败后可重载重试。

## 适配边界

- 管理器采用 336 × 480 的系统控件布局。模块包只携带 LVGL 8 启动图标，主题单独传输。该构建与 LVGL 9 资源分包。
- LVGL 8 的 `/` 驱动处理普通文件，`S:` 驱动处理归档成员。清单推荐使用 `/system/image/launcher/alarm.rle`，也可写 `S:/system/image/launcher/alarm.rle`。两者归一化为同一路径。精确映射和目录映射都支持，混搭可用 `@system` 覆盖单图。
- 仅处理只读打开的 `.rle` 和 `.bin` 图片。启动器测试包使用 96 × 96、四字节 LVGL 8 图头、256 色 BGRA 调色板。压缩图使用单字节单元的 RLE。9 Pro 的 `launcher.res` 和其他型号的图标路径、格式不同。
- 模块检查图片头、文件长度和压缩布局。文件缺失、检查失败或 16 个归档替换句柄已用尽时使用系统资源。运行时不逐字节验证压缩流，请先离线解码。已打开的替换句柄在切换主题后继续读取原文件。
- 启动时由 UI 定时器处理已保存的映射。每次手动重载都会清理旧映射和新映射覆盖的 LVGL 8 文件图片缓存，路径未变时也会处理。其他缓存保留，页面在下次绘制时读取新图。错误码 `-2015` 表示图片缓存检查或清理失败。
- 本构建不强制重绘整屏，不替换字体、原生页面背景或快应用图标。

## 固件与验证

| 内容 | 固件身份 |
|---|---|
| Canopus 目标 | `xiaomi-band-9-pro-3.1.190` |
| OTA SHA-256 | `77174e6a39987ba6820796c3a20987c02fd3853fda0b85560bd5bddfad22deb4` |
| vela_ap.bin SHA-256 | `3e264bc267431ec71843cc7c2e4acd928b9280ea39ee1cd888636adcebabf82f` |
| system/image/launcher.res SHA-256 | `b4f7ecbba60bcea271cf06c6cb9050dfe1cc953eff7b6cd1ca1a44069841307d` |

模块启动时检查 AP 版本、构建标识和两组文件驱动回调。清理前核对图片缓存的三项回调、节点大小、条目数量和双向链表。只向固件传入受影响路径的副本，由固件关闭解码器并释放缓存条目。目录规则和 `@system` 例外与文件读取共用同一解析逻辑。

0.3.7 的一次 Mirage 测试中，32 个已缓存启动器图标的像素样本有 6 个匹配主题，26 个匹配原图。ARM 回归测试用罗德岛包重建了相同的缓存状态。使用 0.3.8 清理后，36 个映射的文件读取与再次命中缓存均匹配主题，同时保留无关图片。另有同路径重载、同名多条缓存、恢复系统和再次应用测试。

ARM 测试将交付 ELF 与 Canopus 的指针服务和测试服务链接，在 Unicorn 中运行固件的 LVGL 缓存、解码器分派、文件打开流程和 POSIX 回调。日历测试还运行原生 `event_new_day` 分发和启动器生成流程。测试对比系统的「星期五」与主题的「周五」，覆盖 1 至 31 号、全部星期、跨年、闰日、字号、颜色、偏移、重新打开启动器、恢复系统和生成失败重试。文件存储、分配器、时间和翻译输入、控件与最终绘制由测试程序模拟。固件、主题原图和设备字体均不随模块分发。

## 复现

在仓库根目录使用 Python 3.11 或更高版本、支持 Cortex-M33 的 clang、LLD 和支持此目标的 Canopus SDK。默认 SDK 在同级 `Canopus` 目录。先在 SDK 下执行 `cargo build --locked -p canopus-cli`。按需设置 `CLANG` 和 `LD_LLD`。构建脚本会执行宿主测试。

```sh
export CANOPUS_ROOT="$PWD/../Canopus"
sh scripts/build.sh xiaomi-band-9-pro-3.1.190
```

如有采用 `theme.json` 和 PNG 角色表的 Corona 源主题，可用 Pillow 生成专用测试包和离线预览。脚本会校验 AP 与启动器归档，检查清单中的每个成员并逐图解码。输出路径须为空。

```sh
export RESOURCE_HOOK_FIRMWARE=/path/to/vela_ap.bin
export N67_LAUNCHER=/path/to/system/image/launcher.res
export N67_CRPACK="$PWD/build/n67.crpack"
python3 tools/n67_pack.py /path/to/theme-source \
    --ap "$RESOURCE_HOOK_FIRMWARE" --launcher "$N67_LAUNCHER" \
    --theme-id example_n67 --output "$N67_CRPACK" --preview build/n67-preview.html \
    --version 0.10.1 --version-code 11
```

生成完整交付包时，固件测试的 Python 环境需要 `unicorn` 和 `pyelftools`。可通过 `FIRMWARE_PYTHON` 指定。设置 `N67_CRPACK` 后，测试会额外运行实际资源包的传输、安装、配置发布和 ARM 读取。未设置时运行内置测试样本。

```sh
python3 scripts/build-delivery.py dist/n67-test \
    --target xiaomi-band-9-pro-3.1.190 --firmware-tests
```
