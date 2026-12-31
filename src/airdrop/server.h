// A very small web server for the phone, only for the local network. It has one page,
// which is the same for everybody, and two addresses that answer who has the key.
#pragma once
#include <ws2tcpip.h>

#include <list>
#include <set>
#include <thread>

#include "hub.h"
#include "../core/join.h"

namespace airdrop {

inline constexpr unsigned char kPageBytes[] = {
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wc23-extensions"
#embed "page.html"
#pragma clang diagnostic pop
};
inline const std::string& Page() {
    static const std::string page((const char*)kPageBytes, sizeof(kPageBytes));
    return page;
}

class Server {
   public:
    std::string icon;  // A PNG, for the home screen of the phone.

    ~Server() { Stop(); }

    // Only on the one address, so that nothing else can be reached through others.
    bool Start(Hub& hub, IN_ADDR address, UINT8 prefix, int firstPort, int ports) {
        Stop();
        m_hub = &hub, m_mask = prefix ? htonl(0xFFFFFFFFu << (32 - std::min<int>(prefix, 32))) : 0, m_own = address;
        WSADATA data;
        if (WSAStartup(MAKEWORD(2, 2), &data)) return false;
        m_started = true;
        m_listen = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        const BOOL alone = TRUE;
        setsockopt(m_listen, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, (const char*)&alone, sizeof(alone));
        sockaddr_in at{};
        at.sin_family = AF_INET, at.sin_addr = address;
        for (m_port = firstPort; m_port < firstPort + ports; m_port++) {
            at.sin_port = htons((u_short)m_port);
            if (bind(m_listen, (const sockaddr*)&at, sizeof(at)) == 0) break;
        }
        if (m_listen == INVALID_SOCKET || m_port == firstPort + ports || listen(m_listen, 16) != 0) {
            Log(Format(L"AirDrop: can't listen, %d", WSAGetLastError()));
            Stop();
            return false;
        }
        char text[INET_ADDRSTRLEN] = "";
        inet_ntop(AF_INET, &address, text, sizeof(text));
        m_host = std::string(text) + ":" + std::to_string(m_port);
        m_stop = false;
        m_thread = std::thread([this] { Accept(); });
        return true;
    }
    void Stop() {
        m_stop = true;
        if (m_listen != INVALID_SOCKET) {
            closesocket(m_listen);
            m_listen = INVALID_SOCKET;
        }
        JoinThread(m_thread);
        {
            std::lock_guard lock(m_mutex);
            for (Guest& guest : m_guests) shutdown(guest.socket, SD_BOTH);
        }
        for (Guest& guest : m_guests) {
            JoinThread(guest.thread);
            closesocket(guest.socket);
        }
        m_guests.clear();
        m_host.clear();
        if (m_started) WSACleanup();
        m_started = false;
    }
    const std::string& Host() const { return m_host; }  // Where it is: "192.168.0.5:52480".
    bool Runs() const { return m_listen != INVALID_SOCKET; }

   private:
    static constexpr size_t kHead = 8 << 10, kMostBody = kPiece + (512 << 10), kMostGuests = 24, kMostEach = 12;

    struct Guest {
        SOCKET socket;
        ULONG from;
        std::thread thread;
        std::atomic<bool> over = false;
        Guest(SOCKET s, ULONG f) : socket(s), from(f) {}
    };
    struct Request {
        std::string method, path, body;
        bool keep = true;
    };

    void Accept() {
        while (!m_stop) {
            fd_set set;
            FD_ZERO(&set);
            FD_SET(m_listen, &set);
            timeval wait{0, 400000};
            const int ready = select(0, &set, nullptr, nullptr, &wait);
            for (auto it = m_guests.begin(); it != m_guests.end();) {
                if (it->over) {
                    it->thread.join();
                    closesocket(it->socket);
                    std::lock_guard lock(m_mutex);
                    it = m_guests.erase(it);
                } else {
                    ++it;
                }
            }
            if (ready <= 0) {
                if (ready < 0 && !m_stop) Sleep(200);
                continue;
            }
            sockaddr_in from{};
            int size = sizeof(from);
            const SOCKET socket = accept(m_listen, (sockaddr*)&from, &size);
            if (socket == INVALID_SOCKET) continue;
            const ULONG who = from.sin_addr.s_addr;
            // Only from the same network, and not so many that nobody else gets in.
            if ((who & m_mask) != (m_own.s_addr & m_mask) || m_guests.size() >= kMostGuests || std::count_if(m_guests.begin(), m_guests.end(), [&](Guest& g) { return g.from == who; }) >= (int)kMostEach) {
                closesocket(socket);
                continue;
            }
            const DWORD in = 20000, out = 20000;
            const BOOL now = TRUE;
            setsockopt(socket, SOL_SOCKET, SO_RCVTIMEO, (const char*)&in, sizeof(in));
            setsockopt(socket, SOL_SOCKET, SO_SNDTIMEO, (const char*)&out, sizeof(out));
            setsockopt(socket, IPPROTO_TCP, TCP_NODELAY, (const char*)&now, sizeof(now));
            std::lock_guard lock(m_mutex);
            Guest& guest = m_guests.emplace_back(socket, who);
            guest.thread = std::thread([this, &guest] {
                Serve(guest.socket);
                shutdown(guest.socket, SD_BOTH);
                guest.over = true;
            });
        }
    }

    void Serve(SOCKET socket) {
        std::string rest;
        for (Request request; !m_stop && Read(socket, rest, request);) {
            std::string answer;
            bool ok = true;
            if (request.method == "GET") {
                if (request.path == "/") {
                    ok = Send(socket, "200 OK", "text/html; charset=utf-8", Page(), request.keep);
                } else if (request.path == "/icon.png" && !icon.empty()) {
                    ok = Send(socket, "200 OK", "image/png", icon, request.keep);
                } else {
                    ok = Send(socket, "404 Not Found", "text/plain", "", request.keep);
                }
            } else if (request.path == "/hello" ? m_hub->Hello(request.body, answer) : m_hub->Handle(request.path.substr(3), request.body, answer)) {
                ok = Send(socket, "200 OK", "application/octet-stream", answer, request.keep);
            } else {
                ok = Send(socket, "403 Forbidden", "text/plain", "", request.keep);
            }
            if (!ok || !request.keep) return;
            request = {};
        }
    }

    static bool More(SOCKET socket, std::string& rest) {
        char buffer[16 << 10];
        const int got = recv(socket, buffer, sizeof(buffer), 0);
        if (got <= 0) return false;
        rest.append(buffer, (size_t)got);
        return true;
    }
    // False ends the connection. Who has no session can't send more than a few bytes.
    bool Read(SOCKET socket, std::string& rest, Request& request) {
        const double start = Seconds();
        size_t end;
        while ((end = rest.find("\r\n\r\n")) == std::string::npos) {
            if (rest.size() > kHead || (Seconds() - start > 30) || !More(socket, rest)) return false;
        }
        if (end > kHead) return false;
        const std::string head = rest.substr(0, end + 2);
        rest.erase(0, end + 4);
        const size_t line = head.find("\r\n"), a = head.find(' '), b = a == std::string::npos ? a : head.find(' ', a + 1);
        if (b == std::string::npos || b > line || head.compare(b + 1, 7, "HTTP/1.") != 0) return false;
        request.method = head.substr(0, a), request.path = head.substr(a + 1, b - a - 1);
        request.keep = head[b + 8] == '1';
        unsigned long long length = 0;
        bool host = false, sized = false;
        for (size_t at = line + 2; at < head.size();) {
            const size_t to = head.find("\r\n", at), colon = head.find(':', at);
            if (colon == std::string::npos || colon > to) return false;
            std::string name = head.substr(at, colon - at), value = head.substr(colon + 1, to - colon - 1);
            for (char& c : name) c = (char)(c >= 'A' && c <= 'Z' ? c + 32 : c);
            value.erase(0, value.find_first_not_of(" \t"));
            while (!value.empty() && (value.back() == ' ' || value.back() == '\t')) value.pop_back();
            if (name == "host") {
                // A page from elsewhere whose name was made to lead here isn't meant.
                if (host || value != m_host) return false;
                host = true;
            } else if (name == "content-length") {
                if (sized || value.empty() || value.size() > 9 || value.find_first_not_of("0123456789") != std::string::npos) return false;
                length = std::stoull(value), sized = true;
            } else if (name == "transfer-encoding") {
                return false;
            } else if (name == "connection") {
                for (char& c : value) c = (char)(c >= 'A' && c <= 'Z' ? c + 32 : c);
                if (value == "close") request.keep = false;
            }
            at = to + 2;
        }
        if (!host) return false;
        const bool get = request.method == "GET", hello = request.method == "POST" && request.path == "/hello";
        const bool session = request.method == "POST" && request.path.starts_with("/s/") && m_hub->Knows(request.path.substr(3));
        if (get) return length == 0;
        if (!hello && !session) {
            if (request.method == "POST" && request.path.starts_with("/s/") && length <= 4096) {
                // So that the phone knows that it has to say hello again.
                while (rest.size() < length) if (!More(socket, rest)) return false;
                Send(socket, "403 Forbidden", "text/plain", "", false);
            }
            return false;
        }
        if (length > (hello ? 4096 : kMostBody)) return false;
        request.body.reserve((size_t)length);
        while (rest.size() < length) {
            // Whoever sends one byte now and then doesn't keep a place for long.
            if (Seconds() - start > 120 || m_stop || !More(socket, rest)) return false;
        }
        request.body = rest.substr(0, (size_t)length);
        rest.erase(0, (size_t)length);
        return true;
    }

    static bool Send(SOCKET socket, PCSTR status, PCSTR type, const std::string& body, bool keep) {
        std::string all = std::string("HTTP/1.1 ") + status + "\r\nContent-Type: " + type + "\r\nContent-Length: " + std::to_string(body.size()) +
                          "\r\nCache-Control: no-store\r\nX-Content-Type-Options: nosniff\r\nReferrer-Policy: no-referrer\r\nX-Frame-Options: DENY\r\n"
                          "Content-Security-Policy: default-src 'none'; script-src 'unsafe-inline'; style-src 'unsafe-inline'; img-src 'self' blob: data:; connect-src 'self'; base-uri 'none'; form-action 'none'; frame-ancestors 'none'\r\n"
                          "Connection: " + (keep ? "keep-alive" : "close") + "\r\n\r\n";
        all += body;
        for (size_t at = 0; at < all.size();) {
            const int sent = send(socket, all.data() + at, (int)std::min<size_t>(all.size() - at, 1 << 20), 0);
            if (sent <= 0) return false;
            at += (size_t)sent;
        }
        return true;
    }

    Hub* m_hub = nullptr;
    SOCKET m_listen = INVALID_SOCKET;
    IN_ADDR m_own{};
    ULONG m_mask = 0;
    int m_port = 0;
    std::string m_host;
    std::atomic<bool> m_stop = true;
    bool m_started = false;
    std::thread m_thread;
    std::mutex m_mutex;
    std::list<Guest> m_guests;
};

}  // namespace airdrop
