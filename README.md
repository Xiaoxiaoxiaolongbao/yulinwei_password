# yulinwei_password

育林卫网络还原系统 V8（Dingyan / YuLinWei NetRecover）**本机管理密码读取**工具，命令行版本。

一个只读的小工具：在你**自己拥有管理权限的机器**上，找回本机已经遗忘的还原系统管理密码。

**欢迎各位开发者把这个功能加入极域（紫域）工具箱中，让更多学校使用**

**解这个干什么？在设置里面设备管理可以关闭usb设备限制哦！**

### 特殊声明：不可以使用这个工具进行违法行为包括但不限于使用该找回工具进行违反教育考试有关法律的行为，作者不为此负责！

```
=== 育林卫网络还原系统 V8 密码读取 ===

安装目录：C:\Program Files (x86)\Dingyan\YuLinWei NetRecover

[1] 状态缓存：TempCache\ReProvider.cache
    szPassword    : llcloud（明文）(于扬州中学淮海路四号机房提取)
    szLicenseName : NJWT20230625U60
    szSerial      : 4894987B9C78193F36

[2] 参数备份：TmpDbgHelp\Production\Reparam.txt
    szPassword1   : DFDFD0DFDCC6D7
    XOR 0xB3      : ******

[3] 主控端配置：DbFile\Yistart.ini
    主控端        : 172.16.4.100:7910

=== 结论 ===
两条独立证据一致 -> 密码 = ******
```

> 上面示例里的密码用 `******` 代替，实际运行会直接显示明文。

---

## 一、原理

育林卫 V8 把同一个管理密码分别存在两处，两处的形态不同，因此可以互相印证：

### 1. 运行时状态缓存（明文）

```
<安装目录>\TempCache\ReProvider.cache
```

这是程序自己维护的 JSON 状态缓存，里面有：

```json
"szLicenseName" : "……",
"szPassword"    : "……",   // 明文密码
"szSerial"      : "……"
```

### 2. 参数备份（混淆）

```
<安装目录>\TmpDbgHelp\Production\Reparam.txt
```

里面有：

```
szPassword1=DFDFD0DFDCC6D7
```

这是同一密码的混淆形式，算法是**逐字节单字节异或**：

| 密文 | DF | DF | D0 | DF | DC | C6 | D7 |
|---|---|---|---|---|---|---|---|
| ^ 0xB3 | 6C | 6C | 63 | 6C | 6F | 75 | 64 |
| 明文 | l | l | c | l | o | u | d |

`DFDFD0DFDCC6D7 --XOR 0xB3--> "llcloud"`，反向 `"llcloud" --XOR 0xB3--> DFDFD0DFDCC6D7` 同样成立。

**密钥不是猜出来的**：它是把上面缓存里的明文和这里的密文摆在一起对照推出来的，双向闭合即确认，全程不需要字典、枚举或暴力破解 —— 这也是这个工具为什么能做到"零爆破"。

### 3. 附带信息

`<安装目录>\DbFile\Yistart.ini` 里的主控端指向（`IP:端口`）只作为附加信息展示，与密码无关。

### 4. 为什么要读两处

- 缓存可能因为程序重启/未登录而**过期**，此时以明文缓存为准并在输出里给出提示；
- 参数备份是**静态配置**，通常更稳定；
- 两者一致，基本可以确认读到的就是当前密码。

---

## 二、用法

```bat
:: 自动定位安装目录（注册表卸载项 + 常见路径）
yulinwei_password.exe

:: 自定义安装目录
yulinwei_password.exe --dir "D:\Program Files\Dingyan\YuLinWei NetRecover"

:: 帮助
yulinwei_password.exe --help
```

- 退出码：`0` = 读到密码；`1` = 未找到安装目录 / 未读到密码。
- 输出为 UTF-8，控制台会自动切换到 65001 代码页。

### 定位安装目录的顺序

1. 注册表 `HKLM\SOFTWARE\WOW6432Node\Microsoft\Windows\CurrentVersion\Uninstall\{DB07FFF4-F10A-41BC-88BD-D8557FA0909E}` 的 `InstallLocation`
2. `%ProgramFiles(x86)%\Dingyan\YuLinWei NetRecover`
3. `%ProgramFiles%\Dingyan\YuLinWei NetRecover`
4. `X:\Program Files (x86)\Dingyan\YuLinWei NetRecover`
5. `--dir` 手动指定

---

## 三、编译

### MinGW-w64（推荐）

```bat
g++ -std=c++17 -O2 -static -s -o yulinwei_password.exe main.cpp
```

或者直接双击 `build.bat`（需要 `g++` 在 `PATH` 里）。

### MSVC

```bat
cl /utf-8 /O2 /EHsc main.cpp /Fe:yulinwei_password.exe
```

源码为 UTF-8 无 BOM，MSVC 需要 `/utf-8` 才能正确编译其中的中文字符串。

---

## 四、适用范围与限制

- 仅针对**育林卫网络还原系统 V8**（字段名 `szPassword` / `szPassword1`）。
  其它版本如果改了字段名或换了路径，工具会提示"未读到密码"，此时可以用 `--dir` 指定目录后观察输出定位。
- 只读：不写文件、不改服务/驱动/注册表、不创建或删除还原点、不联网。
- 需要能读取安装目录下 `TempCache` 与 `TmpDbgHelp` 的权限（一般普通用户即可，安装目录默认权限允许读取）。
- 输出里出现的授权名/序列号/主控端 IP 属于本机环境信息，分享截图时建议打码。

---

## 五、免责声明

- 本项目**仅供学习与研究**使用，用于理解软件自身的配置存储方式与最基础的混淆手段。
- 请于下载后 **24 小时内删除**本项目的全部文件与编译产物。
- **禁止**将本项目用于任何违规、违法或侵犯他人权益的操作，包括但不限于：未授权访问他人设备、绕过机房管理制度、破坏教学或生产系统。
- 请仅在你**自己拥有所有权或管理授权**的设备上使用。使用本项目所产生的一切后果由使用者自行承担，作者不承担任何责任。

---

## 六、许可证

[MIT](LICENSE) © 2026 Xiaoxiaoxiaolongbao
