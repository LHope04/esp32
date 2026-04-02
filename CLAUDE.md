# AGENTS.md
> 每次会话自动加载。所有规则在整个会话中持续有效。

---

## 全局规则

- 未经验证，永远不报告成功
- 每次会话开始必须执行冷启动握手（见下）
- 遇到架构决策时，立即追加到 `.context/decisions.log.md`，不等会话结束
- 报告硬件问题时，必须输出精确测量指引，禁止说"可能是硬件问题"
- 每轮迭代开始前必须声明实验假设和排除目标
- 修改代码前检查 `.context/hardware.context.md`，确认引脚和外设配置

---

## 工具链约定

- 编译：`powershell.exe -ExecutionPolicy Bypass -File do_build.ps1`
- 烧录：`powershell.exe -ExecutionPolicy Bypass -File do_flash.ps1`（目标端口 COM14）
- 串口监听（不复位）：`python serial_watch.py COM14 <秒数> [输出文件]`
- 设备复位：`python reset_device.py COM14`
- BLE 功能测试：`python ble_test.py [all|ping|scan]`
- MAP 文件：`build/esp32.map`
- sdkconfig：`build/config/sdkconfig.h`

---

## 上下文文件

| 文件 | 内容 | 读写规则 |
|------|------|----------|
| `.context/project.context.md` | 模块状态 · todo · Flash/RAM 用量 | 每次会话读取，结束时更新 |
| `.context/hardware.context.md` | 引脚表 · 外设配置 · 时钟 | 每次会话读取，硬件变更时更新 |
| `.context/decisions.log.md` | 架构决策 · 排除方案 | 只追加，不修改历史记录 |

---

## 知识库

路径：`knowledge-base/`（独立仓库，挂载或相对路径引用）

按需检索，匹配当前任务涉及的外设或问题类型：

| 文件 | 检索时机 |
|------|----------|
| `hal-patterns.md` | 开发外设驱动时 |
| `known-bugs.md` | 遇到外设异常 · 初始化问题时 |
| `rtos-patterns.md` | 涉及任务/队列/信号量时 |
| `debug-recipes.md` | 进入调试排查阶段时 |

---

## 冷启动握手（每次新会话必须执行）

```
1. 读取 .context/ 下三个文件
2. 用一段话复述：当前项目是什么 · 哪些模块已完成 · 哪些进行中 · 遗留问题
3. 确认本次任务目标
4. 声明将使用哪个 skill · 完成后更新哪些文件
```

复述示例：
> "当前项目 mechax ESP32-C3，BLE GATT 服务已验证（广播、连接、读写通知均正常），UART1 驱动已初始化，数据路由未开始，协议层 app_protocol 已定义。Flash 用量约 820KB/4MB。本次任务：实现 UART1 接收中断回调，使用 skill-5，完成后更新 project.context.md。"

---

## Skill 索引与选择规则

| 场景 | 执行路径 |
|------|----------|
| 全新项目启动 | skill-0 → skill-1 → skill-2 → skill-3 → skill-4 → skill-5 |
| 已有项目，开发新功能 | skill-0 → skill-4 → skill-5 |
| 遇到硬件相关异常 | skill-2（重新检索）+ knowledge-base |
| 当前功能调试迭代中 | skill-5 |
| 所有功能完成 | skill-6 |
| 任意时刻换新终端 | skill-0 冷启动，然后继续上次 skill |

---

## .skills/ 文件列表

- `.skills/skill-0-memory.md`
- `.skills/skill-1-requirements.md`
- `.skills/skill-2-hardware.md`
- `.skills/skill-3-baseline.md`
- `.skills/skill-4-breakdown.md`
- `.skills/skill-5-iterative-dev.md`
- `.skills/skill-6-integration.md`
