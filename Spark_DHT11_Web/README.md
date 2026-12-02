# Spark_DHT11_Web —— 串口上报 + 手机网页监测

星火 STM32F407ZET6 · CubeMX + CubeIDE · 上位机 Python（HTTP 8765）

```
DHT11(PC13) ─┐
按键 PE0/1/2 ─┼─► STM32 ──► LCD（时间/温湿度）+ 6 位数码管（本地）
             │        └──► USART1(PA9) ─► USB 串口 ─► 电脑上位机 ─► HTTP 8765 ─► 手机浏览器
             └─ 软件时钟（TIM6 1 Hz）
```

开发板**不需要 Wi-Fi**：网络工作全部由电脑承担，手机只是通过局域网读电脑的缓存。

---

## 1. 目录

```
Spark_DHT11_Web/
├── firmware/                 CubeIDE 工程（纯本地功能 + 串口上报）
│   ├── Spark_DHT11_Web.ioc   CubeMX 配置（可直接打开）
│   ├── .cproject / .project  CubeIDE 工程文件
│   ├── Core/Inc|Src          app.c 业务与协议、dht11.c 传感器、lcd.c、seg.c、key.c、tim.c、usart.c、clock.c
│   └── Debug/                Spark_DHT11_Web.elf / .hex / .bin / .map / .list
├── host/                     上位机
│   ├── server.py             串口接收 + 解析缓存 + HTTP 8765 + 校时事务
│   ├── requirements.txt      pyserial
│   └── static/index.html     手机页面（深色科技风）
└── docs/
    ├── 验收记录.md           T1–T10 输入/预期/证据表（打印后手填实测）
    └── 报告要点.md           实验报告结构与几个必答题的标准答案
```

---

## 2. 硬件与配置（与课件一致）

| 项目 | 取值 |
|---|---|
| 时钟 | HSE 8 MHz → SYSCLK **168 MHz**，APB1 42 MHz（TIM 计数时钟 84 MHz） |
| TIM6 | PSC **8400-1**、ARR **10000-1** → **1 Hz**：软件时钟走秒 + 采集节拍 |
| TIM7 | PSC **84-1**、ARR **1000-1** → **1 kHz**：数码管扫描 + 按键 1 ms 消抖 |
| USART1 | PA9=TX / PA10=RX，**115200-8-N-1**，无硬件流控，接收中断 |
| LCD | ILI9341 320×240，FSMC **NE4**（命令 `0x6C000000+0x7E`，数据 `+0x80`） |
| 数码管 | 6 位共阳，FSMC **NE3**（`0x68000000`），高字节位选、低字节段码 |
| DHT11 | **PC13**，单总线；主机拉低 20 ms，读 40 bit + 校验和 |
| 按键 | PE0 调时、PE1 调分、PE2 调秒（上拉输入，低有效） |
| 下载/调试 | CMSIS-DAP / SWD：PA13/PA14（与串口是两条独立通路） |

> **不要更换 HSE 配置**：以前回显实验用的 HSI 16 MHz 配置会让 TIM6/TIM7 的定时全部偏移。

---

## 3. 串口协议

### 上行（开发板 → 电脑，文本行，`\r\n` 结束）

| 报文 | 示例 | 含义 |
|---|---|---|
| `Hello World` | `Hello World` | 上电一行；上位机据此识别复位并清除旧校时提示 |
| `ENV` | `ENV,12,26.5,53.0,OK` | 序号、温度(℃)、湿度(%RH)、结果；**每 2 s 一条有效样本** |
| `ERR` | `ERR,DHT11,3` | 采集失败，第三字段：1=无响应 2=位宽异常 3=校验和错误；**保留上次读数与时间** |
| `ACK` | `ACK,17` | 每处理一个下行字节回一条，计数 0→255 回绕（旧版是单个二进制字节） |
| `TIME` | `TIME,OK` / `TIME,INVALID` | 一个完整 7 字节日期包的处理结果 |

### 下行（电脑 → 开发板，7 个原始字节，无帧头）

| 字节 | 含义 | 合法范围 |
|---|---|---|
| 0 | 年（2000+） | 0~99 → 2000~2099 |
| 1 | 月 | 1~12 |
| 2 | 日 | 1~当月天数（含闰年 2 月） |
| 3 | 星期 | 1~7（周一~周日） |
| 4/5/6 | 时/分/秒 | 0~23 / 0~59 / 0~59 |

示例：`2026.11.28 星期六 09:41:33` → `1A 0B 1C 06 09 29 21`。整组合法才写时钟，否则回 `TIME,INVALID` 且**不破坏原时钟**。

### 为什么用 0xFF 探测边界

`0xFF` 在**每个字段都非法**（年 2255、月 255、星期 255…），所以 7 个 0xFF 必定被整组拒绝，不会写入一个"混合日期"。用它探测"当前接收位置"是安全的；换成 0x00 会得到 2000-00-00 这类非法值——同样被拒，但 0x00 在"年"字段是合法的，容易与真实数据混淆，所以选 0xFF。

---

## 4. 编译与下载（固件）

1. CubeIDE：`File → Import → General → Existing Projects into Workspace`，选
   `D:\embed\xcc-embed-202402-2411020057\Spark_DHT11_Web\firmware`
2. `Project → Build Project`（Debug），应 **0 error / 0 warning**
3. 下载：`Run → Debug`（CMSIS-DAP），或在工程根目录用 OpenOCD：

```powershell
openocd -f interface/cmsis-dap.cfg -f target/stm32f4x.cfg `
        -c "program Debug/Spark_DHT11_Web.hex verify reset exit"
```
看到 `Verified OK` 与 `Resetting Target` 才算下载成功（串口能通不代表烧写成功）。

4. 独立运行：退出调试会话后按板上 **RST1**，LCD 应显示时间并每秒走字。

---

## 5. 启动上位机

```powershell
cd D:\embed\xcc-embed-202402-2411020057\Spark_DHT11_Web\host
py -m pip install -r requirements.txt      # 只需一次：pyserial
py server.py --list                        # 看可用串口，例如 COM5
py server.py --port COM5 --http 8765       # 启动服务
```

- **先关掉串口助手**：一个程序独占串口，助手和服务同时开会互相抢端口。
- 电脑本机：<http://127.0.0.1:8765/>
- 手机：`http://电脑局域网IP:8765/`（`ipconfig` 查 IP；Windows 防火墙需允许该端口入站）
- 没有硬件时可用 `py server.py --simulate --http 8765` 演示页面（页面会标 **SIMULATE**，不要拿它当实测证据）。

### HTTP 接口

| 接口 | 作用 |
|---|---|
| `GET /` | 返回手机页面 |
| `GET /api/data` | 返回缓存与状态（JSON） |
| `POST /api/sync` | 安排校时事务，**立即返回 202**（只表示已排队） |
| `GET /api/health` | 存活探测 |

`/api/data` 里需要区分的三件事：`connected`（串口是否连接）、`sensor_status`（OK/ERROR/NEVER）、`stale`（超过 7 s 没有新有效样本）。

---

## 6. 校时事务（为什么不是"点一下就成功"）

1. 发 **7 个 0xFF** 探测当前分组边界，记 `TIME,INVALID` 出现在第 `N` 个 `ACK` 之后；
2. 补发 **N mod 7** 个 `0xFF`，把残留字节凑满一组；
3. 重新读取电脑当前时间，发真实的 7 字节日期包；
4. 只认定"本次第 7 个 ACK 之后"的 `TIME`：`TIME,OK` 成功，`TIME,INVALID` 拒绝，3 s 内没有则超时；
5. 网页上的 `POST /api/sync` 只负责排队（202），最终结果从 `/api/data` 的 `sync` 字段读取。

> 探测阶段出现 `TIME,INVALID` 是**正常步骤**，不代表电脑时间不合法。

---

## 7. 分层排错（先设备，再电脑，最后网络）

| 现象 | 先查哪一层 |
|---|---|
| LCD 不亮/不刷新 | 固件：FSMC 时序、背光、`LCD_Init` 是否执行 |
| 串口助手看不到 ENV | 固件：`ENV` 发送位置、波特率、COM 是否选对；DHT11 是否一直 ERR |
| 有 ENV 但网页不动 | 上位机：串口是否被助手占用、`--port` 是否正确、`/api/data` 是否 200 |
| 本机网页正常，手机打不开 | 网络：手机是否在同一个热点、IP 是否电脑的、防火墙入站规则、端口写 8765 不是 8785 |
| 数字一直不动但 not stale | 正常：传感器每 2 s 才采一次；网页每秒刷新只是读缓存 |
| 拔掉 USB 后数字还在 | 应显示"串口断开 + 已过期"；若仍显示新鲜，看 `connected`/`stale` 字段 |

---

## 8. 已知边界（照课件写，不要当成缺陷）

- 基础版**不用 RTC**：复位回到初值、断电不保持、日期不自动跨日（午夜只把时分秒归零）。
- 历史最多 **180** 个样本，服务重启即清空，不是数据库。
- 校时链路**没有请求号**，HTTP 202 不等于校时成功；只有实际日期包的 `TIME,OK` 才算。
- 手机页面显示的是**电脑接收时间**，不是板上时钟；要验证板上时钟必须看 LCD。
- 本工程唯一 HTTP 端口是 **8765**；如果资料里还出现 9000/8766，它们不属于本工程（本机自测若要换端口，用 `--http` 临时指定，提交时仍以 8765 为准）。
