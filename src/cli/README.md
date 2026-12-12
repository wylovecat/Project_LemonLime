# LemonLime 命令行工具 `lemon-cli`

`lemon-cli` 是 LemonLime 的无界面入口：同一套评测核心、同一份 `lemon.ini` 设置，
但不打开窗口。适合逐台判题机、NOI Linux、CI 以及用脚本驱动的赛前赛后流程。

```
lemon-cli <command> [options]
```

`lemon --cli <command> [options]` 是等价的便捷写法：桌面程序会把参数转发给同一目录下的
`lemon-cli` 并把它的输出和退出码原样返回（Windows 上桌面程序是 GUI 子系统，控制台输出必须
经由这个子进程）。

## 子命令

| 命令 | 作用 |
| --- | --- |
| `judge <contest>` | 评测并输出成绩单，默认把结果写回比赛文件 |
| `result <contest>` | 只读取已存成绩，不评测 |
| `list <contest>` | 列出题目与选手 |
| `export <contest>` | 导出成绩单：`--format html\|html-small\|csv` |
| `server <contest>` | 无界面运行在线提交服务（Ctrl-C 退出） |
| `check <contest>` | 静态自检：编译器、`data/`、源文件名约定等，不评测 |
| `selftest <contest> <source>` | 用自己的源文件跑一场，对某个题的数据评测 |

`<contest>` 可以是 `.cdf` 文件，也可以是一个只含一个 `.cdf` 的目录。相对路径中的
`data/`、`source/` 以该比赛目录为基准，与桌面程序一致。

## 常用选项

| 选项 | 说明 |
| --- | --- |
| `--contestant NAME` | 只评测/只看该选手，可重复，也可用逗号分隔 |
| `--task N` | 只评测/只看第 N 题（从 0 开始），可重复 |
| `--format text\|json` | 报告的格式，`json` 供脚本解析 |
| `--output FILE` | 报告写入文件（`-` 表示 stdout） |
| `--color auto\|always\|never` | 文本报告着色，默认 `never`，日志与管道输出保持干净 |
| `--verbose` / `--quiet` | 是否在 stderr 打印评测进度 |
| `--no-save` | `judge` 结束后不回写比赛文件 |
| `--jobs N` | 同时评测的测试点数，覆盖设置里的“最大评测线程数” |
| `--no-prevent-sleep` | 评测期间不申请阻止休眠 |

## 示例

```bash
# 全量评测并输出 JSON，退出码表示是否全部通过
lemon-cli judge contest.cdf --format json > result.json

# 只重测 user1 的第 2 题，回写结果
lemon-cli judge contest.cdf --contestant user1 --task 1

# 打开比赛前先确认这台机器能判
lemon-cli check contest.cdf

# 导出成绩单
lemon-cli export contest.cdf --format csv --output score.csv

# 机房起服务，顺便生成 40 个账号
lemon-cli server contest.cdf --port 8080 --generate-users 40 --user-prefix stu
```

## 退出码

| 码 | 含义 |
| --- | --- |
| 0 | 成功；`judge` 表示全部通过 |
| 1 | 命令跑完了，但不是全部通过（`judge`）或自检发现问题（`check`） |
| 2 | 评测被 SIGINT/SIGTERM 中断，已完成的部分结果仍然保存 |
| 4 | 本构建没有内嵌在线提交服务（`-DENABLE_ONLINE_SERVER=OFF`） |
| 5 | 在线提交服务无法监听指定地址（端口被占用等） |
| 64 | 命令行用法错误（未知选项、未知选手/题号等） |
| 66 | 比赛文件打不开或已损坏 |
| 70 | 内部错误（没有配置编译器、报告写不出去等） |

## 与桌面程序的差异

- 不弹任何对话框；错误打到 stderr，结论由退出码给出。
- 不修改 `lemon.ini`、不写“最近打开的比赛”列表；`--jobs`、`--no-prevent-sleep`
  只作用于本次进程。
- 读取的是桌面程序的同一份设置（`lemon.ini`），所以编译器、时间/内存限制、评测线程数
  都与桌面端一致。全新机器上还没配置编译器时，`judge` 会以退出码 1 直接说明这一点。
- `server` 写出的 `online_users.json` / `online_users_passwords.csv` 与桌面端对话框格式相同。
- `selftest` 会以选手名 `lemon-selftest` 把源文件放进 `source/lemon-selftest/`，
  并在 `judge` 的报告里以该名字出现。

## 实现位置

| 文件 | 内容 |
| --- | --- |
| `src/cli/main.cpp` | 入口：日志、portable 模式、构造 `CliApplication` |
| `src/cli/cliapplication.cpp` | 子命令解析、退出码、`--output` 送达 |
| `src/cli/clicontest.cpp` | 比赛文件的定位、读取（JSON 与旧版二进制）、回写 |
| `src/cli/clijudge.cpp` | 评测调度、信号处理、`check` 与 `selftest` |
| `src/cli/clioutput.cpp` | 成绩单的文本/JSON 渲染（判词固定英文，便于脚本） |
| `src/cli/cliexport.cpp` | HTML 复用 `ExportUtil`，CSV 按同样排名规则写出 |
| `src/cli/cliserver.cpp` | 在线提交服务的命令行运行方式 |
| `cmake/lemon-cli.cmake` | 构建：`lemon-cli-lib` 静态库 + `lemon-cli` 可执行文件 |
| `tests/cli-smoke/` | 端到端测试：真的启动 `lemon-cli` 断言输出与退出码 |