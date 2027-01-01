// AirDrop: names of files, the cipher, the code, who may do what, and files that go both ways.
// With "serve" and a folder it waits for a real browser instead: tests/airdrop_phone.js.
#include "../src/core/base.h"
#include "../src/core/lang.h"
#include <shlwapi.h>
#include <functional>

#include "../src/airdrop/host.h"
#include "../src/airdrop/qr.h"
#include "../src/core/chime.h"

using namespace airdrop;
#define CHECK(x) if (!(x)) { printf("FAILED %s:%d %s\n", __FILE__, __LINE__, #x); return 1; }

// What a phone does, straight on the hub or over a socket.
struct Phone {
    Hub& hub;
    Key key;
    std::string id, session;
    Key own;
    uint64_t count = 0;
    Phone(Hub& h, const Key& k) : hub(h), key(k), id(Hex(Random(16))) {}
    std::string Words(const std::string& name = "Test") { return "{\"id\":\"" + id + "\",\"name\":\"" + name + "\",\"kind\":\"iPhone\"}"; }
    bool Take(const std::string& answer) {
        std::string plain;
        if (!Open(key, answer, plain)) return false;
        const Json said = Json::Read(plain);
        session = said["s"].text, own = FromHex(said["k"].text), count = 0;
        return own.size() == 32;
    }
    bool Hello(const std::string& name = "Test") {
        std::string answer;
        return hub.Hello(Seal(key, Random(12), Words(name)), answer) && Take(answer);
    }
    std::string Next(const std::string& plain) {
        std::string nonce("\1\0\0\0", 4);
        count++;
        for (int i = 0; i < 8; i++) nonce += (char)(count >> 8 * i);
        return Seal(own, nonce, plain);
    }
    std::string last;
    std::string bytes;
    Json Ask(const std::string& what, const std::string& with = "") {
        std::string answer, plain;
        last = Next(what + "\n" + with);
        if (!hub.Handle(session, last, answer) || !Open(own, answer, plain)) return {};
        const size_t line = plain.find('\n');
        bytes = line == std::string::npos ? "" : plain.substr(line + 1);
        return Json::Read(plain.substr(0, line));
    }
};

static std::string Http(const std::string& host, const std::string& all) {
    const SOCKET s = socket(AF_INET, SOCK_STREAM, 0);
    sockaddr_in at{};
    at.sin_family = AF_INET, at.sin_port = htons((u_short)atoi(host.substr(host.find(':') + 1).c_str())), at.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    std::string answer;
    if (connect(s, (sockaddr*)&at, sizeof(at)) == 0) {
        send(s, all.data(), (int)all.size(), 0);
        shutdown(s, SD_SEND);
        char part[4096];
        for (int n; (n = recv(s, part, sizeof(part), 0)) > 0;) answer.append(part, n);
    }
    closesocket(s);
    return answer;
}

static int Serve(const std::wstring& folder) {
    Host host;
    host.Start(folder, "", true);
    host.Want(true, false);
    for (int i = 0; i < 100 && host.Now() != Host::kOn; i++) Sleep(50);
    WriteFileText(folder + L"\\link.txt", host.Link(), false);
    int offered = 0;
    for (const double until = Seconds() + 55; Seconds() < until && !PathFileExistsW((folder + L"\\stop").c_str()); Sleep(30)) {
        for (auto& t : host.hub.Transfers()) {
            if (t.in && t.state == Transfer::kAsking) {
                WriteFileText(folder + L"\\asked.txt", Utf8(Format(L"%s|%s|%zu|%llu|%d", t.with.c_str(), t.files[0].name.c_str(), t.files.size(), t.total, t.thumb != nullptr)), false);
                host.hub.Answer(t.id, t.files[0].name.find(L"nie") == std::wstring::npos);
            }
        }
        if (!offered && PathFileExistsW((folder + L"\\offer").c_str())) {
            for (auto& d : host.hub.Devices()) {
                std::vector<File> files;
                for (PCWSTR name : {L"zdj\u0119cie.png", L"duzy.bin"}) {
                    WIN32_FILE_ATTRIBUTE_DATA data{};
                    GetFileAttributesExW((folder + L"\\" + name).c_str(), GetFileExInfoStandard, &data);
                    files.push_back({name, data.nFileSizeLow, folder + L"\\" + name});
                }
                offered = host.hub.Offer(d.id, files, std::make_shared<std::vector<uint32_t>>((size_t)kThumb * kThumb, 0xFF3070F0));
            }
        }
        if (Transfer t; offered && host.hub.Find(offered, t) && t.Over()) WriteFileText(folder + L"\\offered.txt", std::to_string(t.state), false);
    }
    return 0;
}

int wmain(int argc, WCHAR** argv) {
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    if (argc > 2 && lstrcmpW(argv[1], L"serve") == 0) return Serve(argv[2]);

    // The bell for a file is half as loud as the one of a reminder.
    auto peak = [](const std::vector<BYTE>& wav) {
        int most = 0;
        for (size_t i = 44; i + 1 < wav.size(); i += 2) {
            most = std::max(most, std::abs((int)*(const short*)(wav.data() + i)));
        }
        return most;
    };
    const int full = peak(chime::Make({{0, 1046.5f, 0.35f, 0.36f}}, 1)), half = peak(chime::Make({{0, 1046.5f, 0.35f, 0.36f}}, 1, 0.5f));
    CHECK(full > 1000 && std::abs(full - half * 2) <= 2);

    // ---- Names ----
    CHECK(SafeName(L"Sunset.jpg") == L"Sunset.jpg");
    CHECK(SafeName(L"..\\..\\Windows\\evil.exe") == L"evil.exe" && SafeName(L"/etc/passwd") == L"passwd" && SafeName(L"C:evil") == L"C_evil");
    CHECK(SafeName(L"a.txt:hidden") == L"a.txt_hidden" && SafeName(L"what?.txt. . ") == L"what_.txt" && SafeName(L"..") == T(L"Plik") && SafeName(L"") == T(L"Plik"));
    CHECK(SafeName(L"NUL") == L"_NUL" && SafeName(L"com1.txt") == L"_com1.txt" && SafeName(L"con .jpg") == L"_con .jpg" && SafeName(L"Console.txt") == L"Console.txt" && SafeName(L"LPT\u00B2") == L"_LPT\u00B2");
    CHECK(SafeName(L"zdj\u0119cie\u202Egpj.exe") == L"zdj\u0119ciegpj.exe");
    CHECK(SafeName(std::wstring(400, L'a') + L".jpeg").size() == 120 && SafeName(std::wstring(400, L'a') + L".jpeg").ends_with(L".jpeg"));

    // ---- The cipher and the code, as in RFC 8439 ----
    Key known;
    for (int i = 0; i < 32; i++) known += (char)i;
    const std::string nonce("\0\0\0\0\0\0\0\x4a\0\0\0\0", 12);
    std::string stream(64, '\0'), plain;
    cipher::Stream((const uint8_t*)known.data(), (const uint8_t*)std::string("\0\0\0\x09\0\0\0\x4a\0\0\0\0", 12).data(), 1, (uint8_t*)stream.data(), 64);
    CHECK(Hex(stream.substr(0, 16)) == "10f1e7e4d13b5915500fdd1fa32071c4");
    std::string sealed = Seal(known, nonce, "hello");
    CHECK(Open(known, sealed, plain) && plain == "hello");
    for (size_t i = 0; i < sealed.size(); i++) {
        std::string other = sealed;
        other[i] ^= 4;
        CHECK(!Open(known, other, plain));
    }
    CHECK(Qr::Of("http://192.168.0.10:52480/#" + std::string(43, 'k')).size == 37 && Qr::Of(std::string(400, 'x')).size == 0);

    // ---- Who may do what ----
    WCHAR temp[MAX_PATH] = L"";
    GetTempPathW(MAX_PATH, temp);
    const std::wstring folder = std::wstring(temp) + L"airdrop" + Wide(Hex(Random(4)));
    CreateDirectoryW(folder.c_str(), nullptr);
    auto count = [&] {
        WIN32_FIND_DATAW data;
        int n = -2;
        const HANDLE find = FindFirstFileW((folder + L"\\*").c_str(), &data);
        for (BOOL more = find != INVALID_HANDLE_VALUE; more; more = FindNextFileW(find, &data)) {
            n += !wcschr(data.cFileName, L':');  // Wine makes files of their own out of the marks.
        }
        FindClose(find);
        return n;
    };
    Hub hub;
    hub.folder = folder, hub.computer = L"PC \"\u017B\"";
    const Key key = Random(32);
    std::string answer;
    Phone stranger(hub, Random(32)), emma(hub, key), tom(hub, key);
    CHECK(!stranger.Hello());  // Before there's a key, too.
    hub.SetKey(key);
    CHECK(!stranger.Hello() && emma.Hello("Emma") && tom.Hello("Tom\\u202E\\n"));
    CHECK(hub.Devices().empty());  // Only once it says something with its own key.
    CHECK(emma.Ask("{\"do\":\"look\"}")["computer"].Text() == hub.computer && tom.Ask("{\"do\":\"look\"}")["all"].Size() == 0);
    CHECK(hub.Devices().size() == 2 && hub.Devices()[0].here);
    for (auto& d : hub.Devices()) CHECK(d.name == L"Emma" || d.name == L"Tom");
    // The same once more, someone else's, and out of order.
    CHECK(!hub.Handle(emma.session, emma.last, answer) && !hub.Handle(tom.session, emma.Next("{}"), answer));
    const std::string early = emma.Next("{\"do\":\"look\"}"), late = emma.Next("{\"do\":\"look\"}");
    CHECK(hub.Handle(emma.session, late, answer) && hub.Handle(emma.session, early, answer) && !hub.Handle(emma.session, early, answer) && !hub.Handle(emma.session, late, answer));
    emma.count += 200;
    CHECK(emma.Ask("{\"do\":\"look\"}") && !hub.Handle(emma.session, early, answer));

    // ---- To the computer ----
    const std::string body(kPiece + 1000, 'q');
    const std::string offer = "{\"do\":\"offer\",\"files\":[{\"name\":\"..\\\\a.txt\",\"size\":5},{\"name\":\"a.txt\",\"size\":" + std::to_string(body.size()) + "},{\"name\":\"empty\",\"size\":0}]}";
    auto put = [&](Phone& who, int id, int file, size_t at, const std::string& bytes) { return who.Ask("{\"do\":\"put\",\"id\":" + std::to_string(id) + ",\"file\":" + std::to_string(file) + ",\"at\":" + std::to_string(at) + "}", bytes); };
    int id = emma.Ask(offer, std::string((size_t)kThumb * kThumb * 3, '\x7F'))["id"].Whole();
    Transfer t;
    CHECK(id && hub.Find(id, t) && t.in && t.state == Transfer::kAsking && t.thumb && (*t.thumb)[0] == 0xFF7F7F7F && t.files[0].name == L"a.txt" && t.with == L"Emma");
    CHECK(emma.Ask(offer)["error"].text == "busy");
    CHECK(put(emma, id, 0, 0, "hello")["over"].Is() && count() == 0);  // Nobody said yes.
    hub.Answer(id, true);
    CHECK(put(tom, id, 0, 0, "hello")["over"].Is() && count() == 0);  // It isn't Tom's.
    CHECK(put(emma, id, 0, 0, "hello!")["over"].Is());                 // More than it said.
    Json where = put(emma, id, 0, 0, "hel");
    CHECK(where["file"].Whole() == 0 && where["at"].Whole() == 3);
    where = put(emma, id, 0, 0, "hel");  // The answer got lost.
    CHECK(where["at"].Whole() == 3);
    CHECK(put(emma, id, 0, 3, "lo")["file"].Whole() == 1);
    CHECK(put(emma, id, 1, 0, body.substr(0, kPiece))["at"].Whole() == (int)kPiece && put(emma, id, 1, kPiece, body.substr(kPiece))["file"].Whole() == 2);
    CHECK(put(emma, id, 2, 0, "")["file"].Whole() == 3);
    CHECK(hub.Find(id, t) && t.state == Transfer::kDone && t.done == t.total && t.Part() == 1 && count() == 3);
    CHECK(ReadFileText(folder + L"\\a.txt") == "hello" && ReadFileText(folder + L"\\a 2.txt", 1 << 24) == body && t.files[1].path == folder + L"\\a 2.txt");
    if (const std::string mark = ReadFileText(folder + L"\\a.txt:Zone.Identifier"); !mark.empty()) CHECK(mark.find("ZoneId=3") != std::string::npos);
    CHECK(put(emma, id, 3, 0, "x")["over"].Is());
    // Said no, stopped here, stopped there: nothing is left of it.
    id = emma.Ask(offer)["id"].Whole();
    hub.Answer(id, false);
    CHECK(emma.Ask("{\"do\":\"look\"}")["all"][1]["state"].text == "declined" && put(emma, id, 0, 0, "hello")["over"].Is());
    for (int i = 0; i < 2; i++) {
        id = emma.Ask(offer)["id"].Whole();
        hub.Answer(id, true);
        put(emma, id, 0, 0, "he");
        CHECK(count() >= 4);
        i ? hub.Stop(id) : (void)emma.Ask("{\"do\":\"stop\",\"id\":" + std::to_string(id) + "}");
        CHECK(count() == 3 && hub.Find(id, t) && t.state == Transfer::kStopped && put(emma, id, 0, 2, "llo")["over"].Is());
    }
    CHECK(emma.Ask("{\"do\":\"offer\",\"files\":[]}")["error"] && emma.Ask("{\"do\":\"offer\",\"files\":[{\"name\":\"x\",\"size\":-1}]}")["error"] && emma.Ask("{\"do\":\"offer\"}")["error"]);

    // ---- To the phone ----
    std::string emmaId;
    for (auto& d : hub.Devices()) emmaId = d.name == L"Emma" ? d.id : emmaId;
    id = hub.Offer(emmaId, {{L"\u017B\"1.txt", 5, folder + L"\\a.txt"}, {L"b", body.size(), folder + L"\\a 2.txt"}}, nullptr);
    auto get = [&](Phone& who, int file, size_t at) { return who.Ask("{\"do\":\"get\",\"id\":" + std::to_string(id) + ",\"file\":" + std::to_string(file) + ",\"at\":" + std::to_string(at) + "}"); };
    const Json seen = emma.Ask("{\"do\":\"look\"}")["all"][4];
    CHECK(id && seen["id"].Whole() == id && seen["files"][0]["name"].Text() == L"\u017B\"1.txt" && !seen["in"].Is() && tom.Ask("{\"do\":\"look\"}")["all"].Size() == 0);
    CHECK(get(emma, 0, 0)["over"].Is());  // Not before it said yes.
    tom.Ask("{\"do\":\"answer\",\"id\":" + std::to_string(id) + ",\"yes\":true}");
    CHECK(hub.Find(id, t) && t.state == Transfer::kAsking);
    emma.Ask("{\"do\":\"answer\",\"id\":" + std::to_string(id) + ",\"yes\":true}");
    CHECK(get(tom, 0, 0)["over"].Is() && get(emma, 2, 0)["over"].Is() && get(emma, -1, 0)["over"].Is() && get(emma, 0, 6)["over"].Is());
    CHECK(!get(emma, 0, 0)["over"] && emma.bytes == "hello");
    get(emma, 1, 0);
    CHECK(emma.bytes == body.substr(0, kPiece));
    get(emma, 1, kPiece);
    CHECK(emma.bytes == body.substr(kPiece));
    emma.Ask("{\"do\":\"got\",\"id\":" + std::to_string(id) + "}");
    CHECK(hub.Find(id, t) && t.state == Transfer::kDone);
    id = hub.Offer(emmaId, {{L"gone", 5, folder + L"\\gone"}}, nullptr);
    emma.Ask("{\"do\":\"answer\",\"id\":" + std::to_string(id) + ",\"yes\":true}");
    CHECK(get(emma, 0, 0)["over"].Is() && hub.Find(id, t) && t.state == Transfer::kFailed);
    // All codes are changed.
    hub.Clear();
    hub.SetKey(Random(32));
    CHECK(!emma.Ask("{\"do\":\"look\"}") && !emma.Hello() && hub.Devices().empty());

    // ---- Over the network ----
    Host host;
    host.Start(folder, "icon", true);
    host.Want(true, false);
    for (int i = 0; i < 100 && host.Now() != Host::kOn; i++) Sleep(50);
    CHECK(host.Now() == Host::kOn);
    const std::string link = host.Link(), at = link.substr(7, link.find('/', 8) - 7);
    CHECK(link.size() - link.find('#') == 44);
    const std::string end = "\r\nHost: " + at + "\r\n\r\n";
    CHECK(Http(at, "GET / HTTP/1.1" + end).find("<title>AirDrop") != std::string::npos);
    CHECK(Http(at, "GET /icon.png HTTP/1.1" + end).ends_with("icon"));
    CHECK(Http(at, "GET /../settings.ini HTTP/1.1" + end).starts_with("HTTP/1.1 404"));
    CHECK(Http(at, "GET / HTTP/1.1\r\nHost: evil.example\r\n\r\n").empty() && Http(at, "GET / HTTP/1.1\r\n\r\n").empty());
    CHECK(Http(at, "POST /hello HTTP/1.1\r\nContent-Length: 3" + end + "abc").starts_with("HTTP/1.1 403"));
    CHECK(Http(at, "POST /hello HTTP/1.1\r\nContent-Length: 900000" + end).empty() && Http(at, "POST /s/00 HTTP/1.1\r\nContent-Length: 900000" + end).empty());
    CHECK(Http(at, "POST /s/00 HTTP/1.1\r\nContent-Length: 3" + end + "abc").starts_with("HTTP/1.1 403"));
    CHECK(Http(at, "POST /hello HTTP/1.1\r\nTransfer-Encoding: chunked" + end).empty() && Http(at, "PUT / HTTP/1.1" + end).empty() && Http(at, std::string(20000, 'x')).empty() && Http(at, "\r\n\r\n\r\n").empty());
    CHECK(Http(at, "POST /hello HTTP/1.1\r\nContent-Length: 3\r\nContent-Length: 4" + end + "abcd").empty());
    const double before = Seconds();
    host.Forget();
    for (int i = 0; i < 100 && (host.Link() == link || host.Link().empty()); i++) Sleep(50);
    CHECK(host.Link() != link && !host.Link().empty());
    host.Stop();
    CHECK(Seconds() - before < 5);
    CHECK(Http(at, "GET / HTTP/1.1" + end).empty());

    // Finds something out without breaking.
    const Address here = Here();
    printf("address %08lx/%d, firewall lets in: %d\n", ntohl(here.ip.s_addr), here.prefix, firewall::LetsIn());
    for (PCWSTR name : {L"\\a.txt", L"\\a 2.txt", L"\\empty"}) DeleteFileW((folder + name).c_str());
    CHECK(count() == 0);
    RemoveDirectoryW(folder.c_str());
    printf("OK\n");
    return 0;
}
