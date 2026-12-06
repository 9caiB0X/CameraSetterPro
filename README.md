# CameraSetterPro

**Author:** KuRnTa  
**Target Game:** Hatsune Miku: Project DIVA Mega Mix+ (Steam `v1.03`)

A [DivaModLoader](https://github.com/blueskythlikesclouds/DivaModLoader) native C++ plugin providing an **in-game Chinese Dear ImGui camera studio**, **Mouse + WASD flight freecam**, **performer tracking (`P1`–`P6`)**, **dynamic sine oscillation**, **FakeVR**, **DSC effects**, and **UTF-8 preset management** with automatic migration from `CameraSetterMMP.ini`.

---

## 功能简介 / Features
- **游戏内中文控制面板（`F4`）**：基于 DirectX 11 与 Dear ImGui（`v1.91.8`，自动加载系统微软雅黑 `msyh.ttc`），无需切窗实时调参。
- **自由飞行摄影模式（`F10`）**：
  - `W / A / S / D`：相机水平方向前后左右移动（标准 OpenGL 右手坐标系基底）
  - `Space / Ctrl`：垂直上升 / 下降（避免占用游戏快捷键）
  - `[ / ]`：滚转角（Roll）调整
  - `鼠标`：自由视角转向，面板内支持 X / Y 轴反向开关
- **快捷控制热键**：
  - `N`：切换隐藏游戏 UI / Sprites
  - `M`：循环切换景深（DOF）模式
  - `F11`：重置相机参数
- **追踪与动态运镜**：
  - `P1`–`P6` 角色位置实时追踪（已针对 Steam `v1.03` 内存结构偏移适配）
  - 正弦动态运镜（Sine Oscillation）与 FakeVR 视角模式
- **DSC 滤镜与特效注入**：直接调用游戏内建 DSC 控制逻辑注入视觉效果。
- **UTF-8 预设槽位与旧版自动迁移**：
  - 原子写入 UTF-8 格式的 `CameraSetterPro.ini`
  - 自动检测并迁移旧版 `CameraSetterMMP.ini`（兼容 UTF-16LE / UTF-8 / ACP 编码及 300 字节 / 600 字符十六进制槽位数据）
  - 面板内可配置预设快捷键开关（`EnablePresetHotkeys`）
- **稳定性保护与静态编译**：
  - MASM64 `LTCG_THUNK` 保护 LTCG 调用点的易失通用/XMM 寄存器与标志位，防止进入 PV 时出现相机函数调用崩溃
  - 内置异常诊断过滤与 `/MT` 静态编译，无额外 VC++ 运行库依赖

---

## 安装与使用 / Installation
1. 安装 **DivaModLoader**。
2. 从 [Releases](../../releases) 下载打包版本（或自行编译后组合 `bin\CameraSetterPro.dll` 与 `mod\` 目录文件），将 `CameraSetterPro` 文件夹放入游戏根目录 `mods\` 下，并在 **DivaModManager** 中启用。
3. 若此前使用过 `CameraSetterMMP`，建议在启用 `CameraSetterPro` 时先禁用 `CameraSetterMMP`（保留 `CameraSetterMMP.ini` 时首次运行会自动迁移预设）。

---

## 目录结构 / Project Layout
```text
diva-camera-pro/
├── build.bat              # VS2022 x64 (ml64 + cl /MT) 构建脚本
├── mod/                   # 模组清单与随包说明 (config.toml / meta.json / README.md)
├── src/                   # 核心源码 (Hook、ASM Thunk、相机数学、DSC、配置迁移、ImGui 界面)
├── tests/                 # 单元测试与 DX11 / Thunk 冒烟测试
└── third_party/           # Git Submodules: Dear ImGui (v1.91.8) 与 MinHook
```

---

## 自行编译 / Build from Source
需要 **Windows 10/11 SDK** 与 **Visual Studio 2022 Build Tools (x64)**：

```bat
git clone --recursive https://github.com/9caiB0X/CameraSetterPro.git
cd CameraSetterPro
build.bat
```

编译产物会生成在 `bin\` 目录：
- `bin\CameraSetterPro.dll`：模组主体 DLL（搭配 `mod\config.toml` 一起部署到 `mods\CameraSetterPro\`）
- `bin\UnitTests.exe`：离线单元测试程序（覆盖结构体二进制兼容、相机数学/坐标基底、UTF-8 配置与 `CameraSetterMMP.ini` 迁移）

---

## 致谢 / Third-Party Libraries
- [Dear ImGui](https://github.com/ocornut/imgui) (`v1.91.8`, MIT License)
- [MinHook](https://github.com/TsudaKageyu/minhook) (BSD-2-Clause License)
- [DivaModLoader](https://github.com/blueskythlikesclouds/DivaModLoader)
