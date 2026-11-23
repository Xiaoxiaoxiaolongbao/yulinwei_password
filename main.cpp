/*
 * yulinwei_password —— 育林卫网络还原系统 V8 密码读取工具（命令行版）
 * ---------------------------------------------------------------------------
 * 用途：在自己拥有管理权限的机器上，找回本机育林卫网络还原系统的管理密码。
 * 特性：纯只读。不写任何文件、不修改服务/驱动/还原点、不联网。
 *
 * 原理（两处互相独立的存储，可用于交叉印证）：
 *   1) <安装目录>\TempCache\ReProvider.cache
 *      育林卫自身维护的 JSON 状态缓存，其中 "szPassword" 字段为明文密码。
 *   2) <安装目录>\TmpDbgHelp\Production\Reparam.txt
 *      保护引擎的参数备份，其中 szPassword1=<HEX> 为同一密码的混淆形式，
 *      混淆方式为逐字节 XOR 0xB3（由上面明文字段与这里的密文字段对照得出，
 *      反向编码同样闭合，因此不需要任何枚举或爆破）。
 *   3) <安装目录>\DbFile\Yistart.ini
 *      主控端指向（IP:端口），仅作为附加信息显示。
 *
 * 编译（MinGW-w64）：
 *   g++ -std=c++17 -O2 -static -s -o yulinwei_password.exe main.cpp
 *
 * 用法：
 *   yulinwei_password.exe                 自动定位安装目录
 *   yulinwei_password.exe --dir "D:\path" 指定安装目录
 *   yulinwei_password.exe --help
 *
 * 退出码：0 = 读到密码；1 = 未找到安装目录或未读到密码
 */

#define _CRT_SECURE_NO_WARNINGS
#include <windows.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

/* 产品卸载项 GUID（用于从注册表定位安装目录） */
static const char *kUninstallGuid = "{DB07FFF4-F10A-41BC-88BD-D8557FA0909E}";
/* 参数备份中密码字段的混淆密钥 */
static const unsigned char kXorKey = 0xB3;
/* 单个配置文件读取上限 */
static const long kMaxFileSize = 8 * 1024 * 1024;

/* ---------------- 基础工具 ---------------- */

/* ANSI(本地代码页) -> UTF-8，保证中文路径在 UTF-8 控制台下正常显示 */
static std::string AnsiToUtf8(const char *szAnsi)
{
	if (!szAnsi || !*szAnsi) return std::string();
	int wlen = MultiByteToWideChar(CP_ACP, 0, szAnsi, -1, NULL, 0);
	if (wlen <= 0) return std::string(szAnsi);
	std::wstring w((size_t)wlen, L'\0');
	MultiByteToWideChar(CP_ACP, 0, szAnsi, -1, &w[0], wlen);
	int ulen = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), -1, NULL, 0, NULL, NULL);
	if (ulen <= 0) return std::string(szAnsi);
	std::string u((size_t)ulen, '\0');
	WideCharToMultiByte(CP_UTF8, 0, w.c_str(), -1, &u[0], ulen, NULL, NULL);
	while (!u.empty() && u.back() == '\0') u.pop_back();
	return u;
}

/* 整文件读取（二进制，只读） */
static bool ReadWholeFile(const char *szPath, std::string &out)
{
	out.clear();
	FILE *f = fopen(szPath, "rb");
	if (!f) return false;
	fseek(f, 0, SEEK_END);
	long n = ftell(f);
	fseek(f, 0, SEEK_SET);
	if (n <= 0 || n > kMaxFileSize) {
		fclose(f);
		return false;
	}
	out.resize((size_t)n);
	size_t got = fread(&out[0], 1, (size_t)n, f);
	fclose(f);
	out.resize(got);
	return got > 0;
}

/* ---------------- 安装目录定位 ---------------- */

static bool DirHasProduct(const char *szDir)
{
	char szProbe[MAX_PATH * 2];
	sprintf(szProbe, "%s\\TempCache", szDir);
	if (GetFileAttributesA(szProbe) != INVALID_FILE_ATTRIBUTES) return true;
	sprintf(szProbe, "%s\\DbFile", szDir);
	if (GetFileAttributesA(szProbe) != INVALID_FILE_ATTRIBUTES) return true;
	sprintf(szProbe, "%s\\Acmpwd.exe", szDir);
	return GetFileAttributesA(szProbe) != INVALID_FILE_ATTRIBUTES;
}

/* 1) 注册表卸载项的 InstallLocation  2) 常见安装路径 */
static bool FindInstallDir(char *szOut, int nOut)
{
	szOut[0] = 0;
	const char *szRoots[2] = {
		"SOFTWARE\\WOW6432Node\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\",
		"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\"
	};
	for (int i = 0; i < 2; i++) {
		char szKey[MAX_PATH * 2];
		sprintf(szKey, "%s%s", szRoots[i], kUninstallGuid);
		HKEY hk = NULL;
		if (RegOpenKeyExA(HKEY_LOCAL_MACHINE, szKey, 0, KEY_QUERY_VALUE, &hk) != ERROR_SUCCESS) continue;
		char szTmp[MAX_PATH * 2] = "";
		DWORD cb = sizeof(szTmp) - 2, type = 0;
		LONG r = RegQueryValueExA(hk, "InstallLocation", NULL, &type, (LPBYTE)szTmp, &cb);
		RegCloseKey(hk);
		if (r != ERROR_SUCCESS || !szTmp[0]) continue;
		size_t len = strlen(szTmp);
		while (len && (szTmp[len - 1] == '\\' || szTmp[len - 1] == '"' || szTmp[len - 1] == ' ')) szTmp[--len] = 0;
		if (!DirHasProduct(szTmp)) continue;
		strncpy(szOut, szTmp, (size_t)nOut - 1);
		szOut[nOut - 1] = 0;
		return true;
	}

	char szPf86[MAX_PATH] = "", szPf[MAX_PATH] = "";
	ExpandEnvironmentStringsA("%ProgramFiles(x86)%", szPf86, MAX_PATH);
	ExpandEnvironmentStringsA("%ProgramFiles%", szPf, MAX_PATH);
	const char *szBase[2] = { szPf86, szPf };
	for (int i = 0; i < 2; i++) {
		/* 环境变量不存在时 Expand 会原样返回 "%ProgramFiles(x86)%" */
		if (!szBase[i][0] || szBase[i][0] == '%') continue;
		char szTry[MAX_PATH * 2];
		sprintf(szTry, "%s\\Dingyan\\YuLinWei NetRecover", szBase[i]);
		if (DirHasProduct(szTry)) {
			strncpy(szOut, szTry, (size_t)nOut - 1);
			szOut[nOut - 1] = 0;
			return true;
		}
	}

	char szWin[MAX_PATH] = "";
	if (GetWindowsDirectoryA(szWin, MAX_PATH)) {
		char szTry[MAX_PATH * 2];
		sprintf(szTry, "%c:\\Program Files (x86)\\Dingyan\\YuLinWei NetRecover", szWin[0]);
		if (DirHasProduct(szTry)) {
			strncpy(szOut, szTry, (size_t)nOut - 1);
			szOut[nOut - 1] = 0;
			return true;
		}
	}
	return false;
}

/* ---------------- 字段解析 ---------------- */

/* 从 JSON 文本里取 "key" : "value"（nth 从 0 开始，跳过之前的同名键） */
static bool JsonStringValue(const std::string &doc, const char *szKey, std::string &val, int nth)
{
	val.clear();
	char szPat[96];
	sprintf(szPat, "\"%s\"", szKey);
	size_t nPat = strlen(szPat), pos = 0;
	int seen = 0;
	while ((pos = doc.find(szPat, pos)) != std::string::npos) {
		size_t p = doc.find(':', pos + nPat);
		if (p == std::string::npos) return false;
		p++;
		while (p < doc.size() && (doc[p] == ' ' || doc[p] == '\t' || doc[p] == '\r' || doc[p] == '\n')) p++;
		if (p >= doc.size() || doc[p] != '"') {
			pos = p;
			continue;
		}
		size_t q = doc.find('"', p + 1);
		if (q == std::string::npos) return false;
		if (seen++ < nth) {
			pos = q + 1;
			continue;
		}
		val = doc.substr(p + 1, q - p - 1);
		return true;
	}
	return false;
}

/* 逐字节 XOR 0xB3 解 HEX；只接受可打印明文，避免把其它字段误判为密码 */
static bool XorDecodeHex(const char *szHex, std::string &out)
{
	out.clear();
	std::string hex;
	for (const char *p = szHex; *p; p++) {
		char c = *p;
		if (c == ' ' || c == '\t' || c == '\r' || c == '\n') continue;
		bool bHex = (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
		if (!bHex) break;
		hex += c;
	}
	if (hex.size() < 2 || (hex.size() % 2)) return false;
	for (size_t i = 0; i < hex.size(); i += 2) {
		char b[3] = { hex[i], hex[i + 1], 0 };
		int v = (int)strtol(b, NULL, 16);
		unsigned char ch = (unsigned char)(v ^ kXorKey);
		if (ch == 0) break;
		if (ch < 0x20 || ch > 0x7e) return false;
		out += (char)ch;
	}
	return !out.empty();
}

/* 在文本文件里找 key=<值>（值取到行尾） */
static bool LineValue(const char *szPath, const char *szKey, std::string &val)
{
	val.clear();
	std::string doc;
	if (!ReadWholeFile(szPath, doc)) return false;
	size_t p = doc.find(szKey);
	if (p == std::string::npos) return false;
	p += strlen(szKey);
	while (p < doc.size() && (doc[p] == ' ' || doc[p] == '\t' || doc[p] == '=' || doc[p] == ':')) p++;
	size_t q = p;
	while (q < doc.size() && doc[q] != '\r' && doc[q] != '\n') q++;
	val = doc.substr(p, q - p);
	return !val.empty();
}

/* 文本里找第一个 IPv4[:端口]（主控端指向） */
static bool FindFirstIp(const std::string &doc, std::string &out)
{
	out.clear();
	for (size_t i = 0; i + 8 <= doc.size(); i++) {
		int a = 0, b = 0, c = 0, d = 0, used = 0;
		if (sscanf(doc.c_str() + i, "%3d.%3d.%3d.%3d%n", &a, &b, &c, &d, &used) != 4) continue;
		if (a > 255 || b > 255 || c > 255 || d > 255 || used <= 0) continue;
		char buf[64];
		const char *p = doc.c_str() + i + used;
		int port = 0, used2 = 0;
		if (*p == ':' && sscanf(p, ":%5d%n", &port, &used2) == 1 && port > 0 && port < 65536)
			sprintf(buf, "%d.%d.%d.%d:%d", a, b, c, d, port);
		else
			sprintf(buf, "%d.%d.%d.%d", a, b, c, d);
		out = buf;
		return true;
	}
	return false;
}

/* ---------------- 主流程 ---------------- */

static void ShowHelp()
{
	printf("yulinwei_password —— 育林卫网络还原系统 V8 密码读取（只读）\n\n");
	printf("用法：\n");
	printf("  yulinwei_password.exe                 自动定位安装目录并读取\n");
	printf("  yulinwei_password.exe --dir <目录>    指定安装目录\n");
	printf("  yulinwei_password.exe --help          显示本帮助\n\n");
	printf("说明：\n");
	printf("  · 只读取两处自身存储的文件，不写盘、不改服务/驱动/还原点、不联网；\n");
	printf("  · 退出码 0 表示读到密码，1 表示未找到目录或未读到密码。\n");
}

int main(int argc, char **argv)
{
	SetConsoleOutputCP(65001);   /* 控制台按 UTF-8 输出 */

	char szDir[MAX_PATH * 2] = "";
	bool bUserDir = false;

	for (int i = 1; i < argc; i++) {
		if (!strcmp(argv[i], "--help") || !strcmp(argv[i], "-h") || !strcmp(argv[i], "/?")) {
			ShowHelp();
			return 0;
		}
		if (!strcmp(argv[i], "--dir") || !strcmp(argv[i], "-d")) {
			if (i + 1 >= argc) {
				printf("缺少 --dir 的目录参数。\n");
				return 1;
			}
			strncpy(szDir, argv[++i], sizeof(szDir) - 1);
			bUserDir = true;
			continue;
		}
		if (argv[i][0] != '-' && !bUserDir) {
			strncpy(szDir, argv[i], sizeof(szDir) - 1);
			bUserDir = true;
		}
	}

	printf("=== 育林卫网络还原系统 V8 密码读取 ===\n\n");

	if (bUserDir) {
		if (!DirHasProduct(szDir)) {
			printf("[!] 指定目录不像育林卫安装目录：%s\n", AnsiToUtf8(szDir).c_str());
			return 1;
		}
	} else if (!FindInstallDir(szDir, sizeof(szDir))) {
		printf("[!] 未找到安装目录。已尝试：\n");
		printf("    · 注册表卸载项 %s 的 InstallLocation\n", kUninstallGuid);
		printf("    · %%ProgramFiles(x86)%%\\Dingyan\\YuLinWei NetRecover\n");
		printf("    · %%ProgramFiles%%\\Dingyan\\YuLinWei NetRecover\n\n");
		printf("    如果是自定义安装路径，请用 --dir 指定。\n");
		return 1;
	}

	printf("安装目录：%s\n\n", AnsiToUtf8(szDir).c_str());

	char szPath[MAX_PATH * 3];
	std::string sDoc, sPwdCache, sPwdParam, sParamRaw, sLic, sSn, sGw;
	bool bCache = false, bParam = false;

	/* 1) 明文缓存 */
	sprintf(szPath, "%s\\TempCache\\ReProvider.cache", szDir);
	printf("[1] 状态缓存：TempCache\\ReProvider.cache\n");
	if (ReadWholeFile(szPath, sDoc)) {
		if (JsonStringValue(sDoc, "szPassword", sPwdCache, 0) && !sPwdCache.empty()) bCache = true;
		JsonStringValue(sDoc, "szLicenseName", sLic, 0);
		JsonStringValue(sDoc, "szSerial", sSn, 0);
		printf("    szPassword    : %s\n", bCache ? sPwdCache.c_str() : "(空/无此字段)");
		printf("    szLicenseName : %s\n", sLic.empty() ? "(无)" : sLic.c_str());
		printf("    szSerial      : %s\n", sSn.empty() ? "(无)" : sSn.c_str());
	} else {
		printf("    (文件不存在或不可读)\n");
	}

	/* 2) 参数备份 + XOR 0xB3 */
	sprintf(szPath, "%s\\TmpDbgHelp\\Production\\Reparam.txt", szDir);
	printf("\n[2] 参数备份：TmpDbgHelp\\Production\\Reparam.txt\n");
	if (LineValue(szPath, "szPassword1", sParamRaw)) {
		if (XorDecodeHex(sParamRaw.c_str(), sPwdParam)) bParam = true;
		printf("    szPassword1   : %s\n", sParamRaw.c_str());
		printf("    XOR 0x%02X      : %s\n", (unsigned)kXorKey, bParam ? sPwdParam.c_str() : "(不可解)");
	} else {
		printf("    (文件不存在或没有 szPassword1 字段)\n");
	}

	/* 3) 主控端指向 */
	sprintf(szPath, "%s\\DbFile\\Yistart.ini", szDir);
	printf("\n[3] 主控端配置：DbFile\\Yistart.ini\n");
	if (ReadWholeFile(szPath, sDoc) && FindFirstIp(sDoc, sGw))
		printf("    主控端        : %s\n", sGw.c_str());
	else
		printf("    (未读到)\n");

	/* 结论 */
	printf("\n=== 结论 ===\n");
	const char *szPwd = NULL;
	if (bCache && bParam) {
		if (sPwdCache == sPwdParam) {
			szPwd = sPwdCache.c_str();
			printf("两条独立证据一致 -> 密码 = %s\n", szPwd);
		} else {
			szPwd = sPwdCache.c_str();
			printf("两条证据不一致（缓存可能已过期），以缓存为准 -> 密码 = %s\n", szPwd);
		}
	} else if (bCache) {
		szPwd = sPwdCache.c_str();
		printf("仅缓存命中 -> 密码 = %s\n", szPwd);
	} else if (bParam) {
		szPwd = sPwdParam.c_str();
		printf("仅参数备份命中（XOR 0x%02X）-> 密码 = %s\n", (unsigned)kXorKey, szPwd);
	} else {
		printf("未读到密码：版本字段可能不同，或当前权限不足。\n");
	}

	printf("\n本次操作均为只读，未修改任何文件、服务、驱动与还原点。\n");
	return szPwd ? 0 : 1;
}
