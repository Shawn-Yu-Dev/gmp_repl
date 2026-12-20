# gmp_repl

基于 GMP（`gmpxx` + `gmp`）的 C++20 交互式任意精度计算器，支持浮点（默认 100 位十进制有效数字，额外 64 位保护位）与精确有理数双模式。

## 构建与测试

```sh
cmake -B build -G Ninja -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
cmake --build build --parallel
ctest --test-dir build --output-on-failure
```

依赖：CMake >= 3.20、支持 C++20 的编译器、GMP/GMPXX；若检测到 GNU readline，会启用方向键历史记录与 Tab 补全。链接顺序保证 `gmpxx` 在 `gmp` 之前。

## 运行

```sh
./build/gmp_repl
```

也可以从标准输入批量求值（每行一个表达式或命令，不显示提示符；任意一行出错时退出码为 1，但会继续处理后续行）：

```sh
printf '1/3 + 1/6\n:mode rat\n1/3 + 1/6\n' | ./build/gmp_repl
```

## 浮点模式示例

```text
gmp_repl [float:100]> :prec 50
gmp_repl [float:50]> sqrt(2)
1.4142135623730950488016887242096980785696718753769
gmp_repl [float:50]> pi()
3.1415926535897932384626433832795028841971693993751
gmp_repl [float:50]> exp(1)
2.7182818284590452353602874713526624977572470937
gmp_repl [float:50]> ln(2)
0.69314718055994530941723212145817656807550013436026
gmp_repl [float:50]> sin(1)
0.84147098480789650665250232163029899962256306079837
gmp_repl [float:50]> cos(1)
0.54030230586813971740093660744297660373231042061792
gmp_repl [float:50]> (-2)^3
-8
gmp_repl [float:50]> (-2)^-3
-0.125
```

## 精确有理数模式示例

```text
gmp_repl [float:100]> :mode rat
gmp_repl [rat:100]> 1/3 + 1/6
1/2
gmp_repl [rat:100]> 0.1 + 0.2
3/10
gmp_repl [rat:100]> (-2/3)^-3
-27/8
gmp_repl [rat:100]> sqrt(81/16)
9/4
gmp_repl [rat:100]> x = 1/3 + 1/6
1/2
gmp_repl [rat:100]> ans * 4
2
```

## 变量与命令

```text
gmp_repl [float:100]> x = 2^100
1267650600228229401496703205376
gmp_repl [float:100]> ans + x
2535301200456458802993406410752
gmp_repl [float:100]> :vars
ans = 2535301200456458802993406410752
x = 1267650600228229401496703205376
gmp_repl [float:100]> :del x
gmp_repl [float:100]> :clear
gmp_repl [float:100]> :time
timing: on
gmp_repl [float:100]> 1 + 2
3  (0.012 ms)
gmp_repl [float:100]> :help
```

- `:prec <digits>`：设置浮点十进制精度（1..1000000），省略参数的 `pi()` 使用该精度。
- `:mode <float|rat>`：切换浮点/有理数模式。
- `:vars`：列出变量（含自动更新的 `ans`）。
- `:del <var>`：删除变量。
- `:clear`：清空全部变量。
- `:time`：开关计时输出。
- `:help`：显示帮助。
- `:quit` / `:q`：退出；交互模式下 Ctrl+D 也可退出。

## 内建函数

`sqrt abs pow fact gcd lcm mod floor ceil pi exp ln sin cos`

`pi([digits])` 使用 Chudnovsky 公式与二进制分裂实现；`exp`、`ln`、`sin`、`cos` 使用范围归约加泰勒级数，收敛到当前精度。`exp/ln/sin/cos` 仅在浮点模式可用；`sqrt` 在有理数模式下仅当结果是精确有理数平方根时成功，否则提示切换到浮点模式。

## 许可证

本项目基于 **GNU General Public License v3.0 (GPL-3.0)** 开源。

Copyright (C) 2026 Shawn-Yu

你可以自由地使用、修改和分发本软件，但衍生作品也必须使用相同的 GPL-3.0 许可证开源。详情请参阅 [LICENSE](LICENSE) 文件。
