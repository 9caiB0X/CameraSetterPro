# CameraSetterPro 1.0.0

**Author:** KuRnTa  
**Game:** Hatsune Miku: Project DIVA Mega Mix+ (Steam v1.03)  
**Requirement:** [DivaModLoader](https://github.com/blueskythlikesclouds/DivaModLoader)

专为《初音未来：歌姬计划 Mega Mix+》（v1.03）打造的中文原生 C++ 自由摄影与运镜增强插件，基于 DirectX 11 + Dear ImGui + MinHook，并内置旧版 `CameraSetterMMP.ini` 预设自动迁移。

## 默认快捷键（游戏窗口前台生效）
- **`F4`**：打开 / 收起中文 Dear ImGui 摄影控制台
- **`F10`**：切换 Mouse + WASD 自由飞行视角
  - `W / A / S / D`：前后左右平移
  - `Space / Ctrl`：垂直上升 / 下降
  - `[ / ]`：相机滚转（Roll）调整
  - `鼠标移动`：视角转向（面板内支持 X / Y 轴反向切换）
- **`N`**：切换隐藏游戏 UI / Sprites
- **`M`**：循环切换景深（DOF）模式
- **`F11`**：重置相机状态

## 主要功能
- **PV / 角色实时追踪**：支持 `P1`–`P6` 角色目标追踪
- **动态运镜与特殊模式**：正弦波动态运镜（Sine Oscillation）、FakeVR 视角、DSC 滤镜与特效注入
- **UTF-8 预设管理**：配置保存在模组同目录下的 `CameraSetterPro.ini`（含旧版 `CameraSetterMMP.ini` UTF-16LE / UTF-8 / ACP 自动迁移，支持面板内切换 `EnablePresetHotkeys`）
- **静态编译与稳定性**：`/MT` 静态链接编译（无额外 VC++ 运行库依赖），内置 MASM64 `LTCG_THUNK` 寄存器保护与异常诊断过滤

## 注意事项
- 如原安装过 `CameraSetterMMP`，建议在启用 `CameraSetterPro` 时禁用 `CameraSetterMMP`，避免相同热键或相机 Hook 冲突。
