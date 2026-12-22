# 拾取事务离线测试

本目录直接包含生产 pickup 源，同一翻译单元运行实际匿名 namespace 函数，并链接真实 game_bindings/game_hooks/rope_baseline/policy/night_probe/version_guard 与 MinHook 原 C/汇编。没有替代外链实现。

## 输入及边界

- 生命周期测试覆盖七个拾取入口，包括地面移动和游泳更新。测试在独立内存中安装和卸除真实 MinHook；目标跳转至记录参数的 fixture 函数。线程屏障放在生产 CallScope 之前，实际 stop 返回后才进入生产 detour，验证 null trampoline 时原入口回退。
- loader、Game 模块、安装目录和存档均不参与。fixture World 只在自己分配的模拟地址空间放入真实字段布局、COL、slot、registry、loaded-list、wallet。测试中的 Leaf/consumer/generator/Add 函数均为明确的 fixture 输入提供者，并非真实游戏代码。
- loaded pool/quantity/whole-capacity/receipt 测试运行生产 buildBlueprint、allBodyCapacity、submitWithReceipt、observeBonusGeneration、hookAddCore 与 receiptComplete。
- 成功数量来自实际 CHECK/运行计数；编译失败、断言失败和 sources-before/after mismatch 均保留失败工件。

## 当前覆盖

七个入口停止后迟到透传、inflight 保留原 trampoline、关闭后再开保持失活；当前 loaded 节点遍历/周期；候选数量 [100,199]；bonus+main 同钱包的整量预检；完整 receipt 与部分实收/未知实际输出/中途关闭/缺主回执/失活玩家负例。原 RNG 字段和 fixture generator/consumer 计数在 preflight 前后比较，不预调用生成。

## 复现

按项目根目录 `README.md` 执行完整构建。构建目录 `logs/` 下的 `run-pickup_parent_tests.log`、`run-transaction_lifecycle_tests.log` 和 `run-loot-projection.log` 分别记录主流程、生命周期和容量投影验证。

验收依据为 `validation.json` 的构建状态、输入快照及运行记录。通过不代表已在游戏中实测。
