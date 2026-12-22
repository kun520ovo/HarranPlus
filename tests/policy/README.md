# C++17 固定策略核心与离线工装

## 测试边界

- 普通源码工装，不含游戏 SDK、内存偏移、注入入口、界面或倍率配置。
- 这里验证纯策略；正式插件使用 `src/runtime/` 中的运行时实现。两者共享部分规则，但调度、上下文和状态恢复并不相同。
- 断言的参数和对象 ID 均为工装数据，不代表真实游戏参数或运行时验证结果。

## 策略入口

命名空间 `dying_light::policy`，由 `run-policy` 独立验证。跨模块暂停和昼夜边界由 `run-session-timing` 验证。

| 接口 | 责任 |
|---|---|
| `evaluate(Baseline, WorldPhase)` | 从未修改的原版基准计算抓钩、UV 和普通灯；输出类型与基准分开。 |
| `PolicyCore::reset / bindBaseline / rebuild` | 显式代次、每代只绑定一次基准、清空时间状态。 |
| `observe / effective` | 只用游戏世界昼夜和游戏单调时钟；Unknown 不启用夜间效果。 |
| `staminaCost / attackDamage / knockback / damage` | 保留普通武器、特殊抗击退和非坠落伤害逻辑。 |
| `searchDuration / craftDuration` | 普通搜刮时间三分之一；原生配方、材料及任务要求通过后制作时间零。 |
| `ammoCapacity / inventoryCapacity / ammoConsumption / durabilityLoss` | 弹药容量五倍、库存容量三倍；已确认夜间取消弹药消耗和零耐久损耗。 |
| `grappleUse` | 夜间解除储能/等待限制；有效抓点和碰撞判定仍须通过。 |
| `notifyDamage / regenerate` | 白天首次受伤后等待 2 秒，按有效最大 HP 的 20%/秒恢复；继续受击不重置，零 HP 不复活。 |

固定效果：白天抓钩储能 3 次，距离和充能速度 3 倍，夜间无限。全天跑酷免体力，普通近战挥击白天原版、夜间免体力。踢击基础伤害 5 倍，击退不变。仅正常坠落免伤。夜间耐久损耗和库存弹药消耗为零。

UV 夜间续航、充能和恢复速度 3 倍，压制 1.25 倍，亮度、距离和光束不变。普通灯白天及夜间亮度和距离 1.5 倍、光束 1.25 倍；Unknown 恢复原版光照。

**UV 续航的两种表达不要叠乘：** `durationSeconds` 是目标续航语义，不是电量上限。底层若用 `drainPerSecond / 3` 实现续航，就保留原版总电量；不要同时把总电量乘三造成九倍续航。资源与 DLL 也应由一个层负责最终值，避免同一倍率双重应用。

简易开锁属于资源覆盖，由 `tools/build_resources.py` 和 `tests/test_resources.py` 验证。

## 生命周期与非法输入

1. 从真实接口取得未修改基准，保存用于撤销；给大于零、严格递增的 `generation`。
2. 调用 `core.rebuild(generation, baseline)`；随后用同代 `SessionFrame`。
3. 暂停、死亡、失效时停止应用输出，先恢复已修改字段。读档、切图、重生、睡觉、安全区重同步及暂停恢复时由绑定层显式换代、重新捕获原版值。昼夜循环本身不要求换代，也不重写基准。
4. `observe -> 原生受伤事件 notifyDamage -> regenerate`。同一时间重复回血没有新增恢复量；无战斗过滤。
5. 旧代回调、零代次和重复换代被忽略。暂停/死亡或非法时间后，同代重新标为活跃仍要新代才恢复。
6. 负数、NaN、Inf、乘法溢出、失去调度分辨率的时间、HP 超范围及容量溢出均不产生可应用结果。`nullopt` 表示本次不应用，由绑定恢复/保留原生值，不继续沿用旧夜间输出。
7. 事件参数来自本次原生计算或不可变原版基准，不把上次修改值作为新 original。实体、线程和 ABI 由真实绑定确认。

## 独立编译命令

以下示例从项目的上一级目录执行。完整构建请参照项目根目录 `README.md`。

### MSVC Developer PowerShell

```powershell
New-Item -ItemType Directory -Force DyingLight-Enhanced/build/policy | Out-Null
cl /nologo /std:c++17 /EHsc /W4 /utf-8 `
  DyingLight-Enhanced/src/policy/policy_core.cpp `
  DyingLight-Enhanced/tests/policy/policy_tests.cpp `
  /Fe:DyingLight-Enhanced/build/policy/policy_tests.exe `
  /Fo:DyingLight-Enhanced/build/policy/
& ./DyingLight-Enhanced/build/policy/policy_tests.exe
```

### GCC / Clang

```powershell
New-Item -ItemType Directory -Force DyingLight-Enhanced/build/policy | Out-Null
g++ -std=c++17 -Wall -Wextra -Wpedantic -O2 `
  DyingLight-Enhanced/src/policy/policy_core.cpp `
  DyingLight-Enhanced/tests/policy/policy_tests.cpp `
  -o DyingLight-Enhanced/build/policy/policy_tests.exe
& ./DyingLight-Enhanced/build/policy/policy_tests.exe
```

不要定义 NDEBUG；工装主动阻止禁用断言的构建。源码覆盖固定值、Unknown、昼夜不叠加、重建/旧代、暂停/死亡、回血边界、非法数值和容量溢出；自动拾取的运行时测试见 `tests/autoloot/` 和 `tests/loot/`。
