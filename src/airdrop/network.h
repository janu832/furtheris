// Which address of this computer a phone can reach, and whether the firewall lets it in.
#pragma once
#include <ws2tcpip.h>

#include <iphlpapi.h>
#include <netfw.h>

#include "../core/base.h"

namespace airdrop {

inline constexpr int kFirstPort = 52480, kPorts = 8;

struct Address {
    IN_ADDR ip{};
    UINT8 prefix = 0;
    explicit operator bool() const { return ip.s_addr != 0; }
    bool operator==(const Address& other) const { return ip.s_addr == other.ip.s_addr && prefix == other.prefix; }
};

// Where the router is, by cable or by Wi-Fi. Not a VPN, and not the inside of a virtual computer.
inline Address Here() {
    Address best;
    int most = 0;
    ULONG size = 16 << 10, lowest = ~0u;
    std::vector<BYTE> buffer;
    for (int i = 0; i < 3; i++) {
        buffer.resize(size);
        const ULONG error = GetAdaptersAddresses(AF_INET, GAA_FLAG_INCLUDE_GATEWAYS | GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST | GAA_FLAG_SKIP_DNS_SERVER, nullptr, (IP_ADAPTER_ADDRESSES*)buffer.data(), &size);
        if (error == NO_ERROR) break;
        if (error != ERROR_BUFFER_OVERFLOW || i == 2) return best;
    }
    for (auto* one = (const IP_ADAPTER_ADDRESSES*)buffer.data(); one; one = one->Next) {
        if (one->OperStatus != IfOperStatusUp || one->IfType == IF_TYPE_SOFTWARE_LOOPBACK || one->IfType == IF_TYPE_TUNNEL || one->IfType == IF_TYPE_PPP) continue;
        const std::wstring name = std::wstring(one->Description ? one->Description : L"") + L" " + (one->FriendlyName ? one->FriendlyName : L"");
        bool made = false;
        for (PCWSTR word : {L"virtual", L"vpn", L"tap-", L"wintun", L"wireguard", L"hyper-v", L"vmware", L"virtualbox", L"wsl", L"hamachi", L"radmin", L"zerotier", L"tailscale", L"bluetooth"}) {
            made |= StrStrIW(name.c_str(), word) != nullptr;
        }
        for (auto* at = one->FirstUnicastAddress; at; at = at->Next) {
            const IN_ADDR ip = ((const sockaddr_in*)at->Address.lpSockaddr)->sin_addr;
            const ULONG n = ntohl(ip.s_addr);
            // Only addresses of a home or an office. One of the whole internet isn't for this.
            const bool home = n >> 24 == 10 || n >> 20 == 0xAC1 || n >> 16 == 0xC0A8;
            if (!home || at->OnLinkPrefixLength < 8 || at->OnLinkPrefixLength > 30) continue;
            const int good = 1 + (one->FirstGatewayAddress ? 4 : 0) + (made ? 0 : 2);
            if (good > most || (good == most && one->Ipv4Metric < lowest)) {
                most = good, lowest = one->Ipv4Metric;
                best = {ip, at->OnLinkPrefixLength};
            }
        }
    }
    return best;
}

inline std::wstring ComputerName() {
    WCHAR name[256] = L"";
    DWORD size = ARRAYSIZE(name);
    return GetComputerNameExW(ComputerNamePhysicalDnsHostname, name, &size) && name[0] ? name : L"PC";
}

namespace firewall {

inline constexpr PCWSTR kRule = L"Furtheris AirDrop";

struct Text {
    BSTR s;
    explicit Text(PCWSTR text) : s(SysAllocString(text)) {}
    ~Text() { SysFreeString(s); }
    Text(const Text&) = delete;
};
inline std::wstring Own() {
    WCHAR path[MAX_PATH] = L"";
    GetModuleFileNameW(nullptr, path, MAX_PATH);
    return path;
}
inline ComPtr<INetFwPolicy2> Policy() {
    ComPtr<INetFwPolicy2> policy;
    CoCreateInstance(__uuidof(NetFwPolicy2), nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&policy));
    return policy;
}
// Those that let something into this program, or keep it out.
template <class F>
inline void EachOfOurs(INetFwPolicy2* policy, F&& each) {
    ComPtr<INetFwRules> rules;
    ComPtr<IUnknown> unknown;
    ComPtr<IEnumVARIANT> list;
    const std::wstring own = Own();
    if (!policy || FAILED(policy->get_Rules(&rules)) || !rules || FAILED(rules->get__NewEnum(&unknown)) || !unknown || FAILED(unknown.As(&list))) return;
    VARIANT one{};
    for (ULONG got = 0; list->Next(1, &one, &got) == S_OK && got; VariantClear(&one)) {
        ComPtr<INetFwRule> rule;
        if (one.vt != VT_DISPATCH || !one.pdispVal || FAILED(one.pdispVal->QueryInterface(IID_PPV_ARGS(&rule)))) continue;
        BSTR path = nullptr;
        NET_FW_RULE_DIRECTION way = NET_FW_RULE_DIR_OUT;
        if (SUCCEEDED(rule->get_Direction(&way)) && way == NET_FW_RULE_DIR_IN && SUCCEEDED(rule->get_ApplicationName(&path)) && path) {
            WCHAR full[MAX_PATH] = L"";
            ExpandEnvironmentStringsW(path, full, MAX_PATH);
            if (lstrcmpiW(full, own.c_str()) == 0) each(rule.Get());
        }
        SysFreeString(path);
    }
}
// Also true if it can't be found out: then Windows asks by itself.
inline bool LetsIn() {
    const ComPtr<INetFwPolicy2> policy = Policy();
    long now = 0;
    if (!policy || FAILED(policy->get_CurrentProfileTypes(&now)) || !now) return true;
    bool on = false;
    for (const NET_FW_PROFILE_TYPE2 kind : {NET_FW_PROFILE2_DOMAIN, NET_FW_PROFILE2_PRIVATE, NET_FW_PROFILE2_PUBLIC}) {
        VARIANT_BOOL is = VARIANT_FALSE;
        on |= (now & kind) && SUCCEEDED(policy->get_FirewallEnabled(kind, &is)) && is;
    }
    if (!on) return true;
    long open = 0;
    bool blocked = false;
    EachOfOurs(policy.Get(), [&](INetFwRule* rule) {
        VARIANT_BOOL enabled = VARIANT_FALSE;
        NET_FW_ACTION action = NET_FW_ACTION_BLOCK;
        long kinds = 0, protocol = 0;
        rule->get_Enabled(&enabled), rule->get_Action(&action), rule->get_Profiles(&kinds), rule->get_Protocol(&protocol);
        // 256: any of them.
        if (enabled && (protocol == NET_FW_IP_PROTOCOL_TCP || protocol == 256)) {
            action == NET_FW_ACTION_ALLOW ? (void)(open |= kinds) : (void)(blocked |= (kinds & now) != 0);
        }
    });
    return !blocked && (open & now) == now;
}
// Needs an administrator, so it runs as `--airdrop-allow` after Windows has asked. Only
// this program, only its ports, and only from the same network.
inline HRESULT Allow() {
    const ComPtr<INetFwPolicy2> policy = Policy();
    ComPtr<INetFwRules> rules;
    ComPtr<INetFwRule> rule;
    if (!policy) return E_FAIL;
    // Windows makes such ones when its question was closed. They'd win.
    EachOfOurs(policy.Get(), [](INetFwRule* one) {
        NET_FW_ACTION action = NET_FW_ACTION_ALLOW;
        if (SUCCEEDED(one->get_Action(&action)) && action == NET_FW_ACTION_BLOCK) one->put_Enabled(VARIANT_FALSE);
    });
    HRESULT hr = policy->get_Rules(&rules);
    if (SUCCEEDED(hr)) hr = CoCreateInstance(__uuidof(NetFwRule), nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&rule));
    if (FAILED(hr)) return hr;
    const Text name(kRule), about(L"Files from phones that scanned the code"), path(Own().c_str()), ports(Format(L"%d-%d", kFirstPort, kFirstPort + kPorts - 1).c_str()), from(L"LocalSubnet");
    rules->Remove(name.s);
    rule->put_Name(name.s), rule->put_Description(about.s), rule->put_ApplicationName(path.s);
    hr = rule->put_Protocol(NET_FW_IP_PROTOCOL_TCP);
    if (SUCCEEDED(hr)) hr = rule->put_LocalPorts(ports.s);
    if (SUCCEEDED(hr)) hr = rule->put_RemoteAddresses(from.s);
    if (SUCCEEDED(hr)) hr = rule->put_Direction(NET_FW_RULE_DIR_IN);
    if (SUCCEEDED(hr)) hr = rule->put_Action(NET_FW_ACTION_ALLOW);
    if (SUCCEEDED(hr)) hr = rule->put_Profiles(NET_FW_PROFILE2_ALL);
    if (SUCCEEDED(hr)) hr = rule->put_Enabled(VARIANT_TRUE);
    return SUCCEEDED(hr) ? rules->Add(rule.Get()) : hr;
}
// Asks for it. Comes back once it's answered. Not on a thread that draws.
inline bool Ask() {
    const std::wstring own = Own();
    SHELLEXECUTEINFOW info{sizeof(info)};
    info.fMask = SEE_MASK_NOASYNC | SEE_MASK_NOCLOSEPROCESS;
    info.lpVerb = L"runas", info.lpFile = own.c_str(), info.lpParameters = L"--airdrop-allow", info.nShow = SW_HIDE;
    if (!ShellExecuteExW(&info) || !info.hProcess) return false;
    WaitForSingleObject(info.hProcess, 30000);
    DWORD code = 1;
    GetExitCodeProcess(info.hProcess, &code);
    CloseHandle(info.hProcess);
    return code == 0;
}

}  // namespace firewall

}  // namespace airdrop
