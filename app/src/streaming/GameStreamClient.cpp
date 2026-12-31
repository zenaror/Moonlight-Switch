#include "GameStreamClient.hpp"
#include "Settings.hpp"
#include "WakeOnLanManager.hpp"
#include <borealis.hpp>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <thread>
#include <vector>

#include <curl/curl.h>
#include <libretro-common/retro_timers.h>
#include <cstring>

#if defined(_WIN32)
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

#include <fmt/core.h>

#if defined(__linux) || defined(__APPLE__)
#include <net/if.h>
#include <sys/ioctl.h>
#endif

#if defined(__SWITCH__)
#include <switch.h>

// TODO: Remove when presented in LibNX
struct ipv6_mreq {
	struct in6_addr ipv6mr_multiaddr;
	unsigned int    ipv6mr_interface;
};
#endif

#if defined(PLATFORM_PSV)
#include <psp2/net/netctl.h>
#endif

#ifndef MULTICAST_DISABLED
extern "C" {
#include <mdns.h>
}
#endif

using namespace brls;

namespace {
void rebind_server_info(SERVER_DATA& server) {
    server.serverInfo.address = server.address.c_str();
    server.serverInfo.serverInfoAppVersion =
        server.serverInfoAppVersion.c_str();
    server.serverInfo.serverInfoGfeVersion =
        server.serverInfoGfeVersion.c_str();
}

std::string host_key(const Host& host) {
#if defined(PLATFORM_SWITCH) && !defined(PLATFORM_SWITCH2)
    const auto mac = Host::mac_key(host.mac);
#else
    const auto& mac = host.mac;
#endif
    if (!mac.empty()) return "mac:" + mac;
    if (!host.address.empty()) {
        return "address:" + host.address;
    }
    if (!host.remoteAddress.empty()) {
        return "remote:" + host.remoteAddress;
    }
    return "hostname:" + host.hostname;
}

void merge_discovered_host(std::vector<Host>& hosts, const Host& host) {
    auto it = std::find_if(hosts.begin(), hosts.end(), [host](const Host& existing) {
        return hosts_match(existing, host);
    });

    if (it == hosts.end()) {
        hosts.push_back(host);
        return;
    }

    if (!host.address.empty()) {
        it->address = host.address;
    }
    if (!host.remoteAddress.empty()) {
        it->remoteAddress = host.remoteAddress;
    }
    if (!host.hostname.empty()) {
        it->hostname = host.hostname;
    }
    if (!host.mac.empty()) {
        it->mac = host.mac;
    }
}

bool is_ipv4_address(const std::string& address) {
    if (address.empty()) {
        return false;
    }

    in_addr parsed{};
    return inet_pton(AF_INET, address.c_str(), &parsed) == 1;
}

std::string strip_ipv4_port(const std::string& address) {
    const auto firstColon = address.find(':');
    if (firstColon == std::string::npos) {
        return address;
    }
    if (address.find(':', firstColon + 1) != std::string::npos) {
        return address;
    }
    return address.substr(0, firstColon);
}

std::string ipv4_port_suffix(const std::string& address) {
    const auto firstColon = address.find(':');
    if (firstColon == std::string::npos) {
        return "";
    }
    if (address.find(':', firstColon + 1) != std::string::npos) {
        return "";
    }
    return address.substr(firstColon);
}

int connect_to_addresses_sync(const std::vector<std::string>& addresses,
                              const std::string& serverCert,
                              std::string& connectedAddress,
                              SERVER_DATA& connectedServer,
                              std::string& error,
                              const std::string& savedMac) {
    if (std::none_of(addresses.begin(), addresses.end(),
                     [](const std::string& address) {
                         return !address.empty();
                     })) {
        error = "Address is Empty";
        return GS_FAILED;
    }

    error = "Address is Empty";
    connectedAddress.clear();
    connectedServer = SERVER_DATA{};

    int result = GS_FAILED;
    for (const auto& address : addresses) {
        if (address.empty()) {
            continue;
        }

        SERVER_DATA serverData{};
        int status = gs_init(&serverData, address, serverCert);
#if defined(PLATFORM_SWITCH) && !defined(PLATFORM_SWITCH2)
        // An unpaired HTTP reply can be useful during discovery. It must
        // never win over the paired PC on another address. A paired host
        // can report a different NIC on each route; prefer the existing pin.
        if (status == GS_OK && (!serverCert.empty() || !savedMac.empty())) {
            if (!serverData.pairedHttps ||
                (serverCert.empty() && (!Host::usable_mac(savedMac) || Host::mac_key(serverData.mac) != Host::mac_key(savedMac)))) {
                if (result != GS_CERT_MISMATCH) {
                    result = GS_WRONG_STATE;
                    error = "Host did not confirm the saved pairing";
                }
                continue;
            }
        }
#else
        (void)savedMac;
#endif
        if (status == GS_OK) {
            connectedAddress = address;
            connectedServer = serverData;
            return GS_OK;
        }

        // Another address failing must not hide a changed certificate
        if (result == GS_CERT_MISMATCH) {
            continue;
        }

        result = status;
        error = gs_error();
    }

    return result;
}

constexpr int WAKE_POLL_ATTEMPTS = 20;
constexpr auto WAKE_POLL_INTERVAL = std::chrono::seconds(1);

#if defined(__linux) || defined(__APPLE__)
bool copy_interface_name(struct ifreq& request, const char* interfaceName) {
    if (interfaceName == nullptr || interfaceName[0] == '\0') {
        return false;
    }

    std::memset(&request, 0, sizeof(request));
    std::strncpy(request.ifr_name, interfaceName, IFNAMSIZ - 1);
    request.ifr_name[IFNAMSIZ - 1] = '\0';
    return true;
}

uint32_t get_ipv4_address_for_interface(int fd, const char* interfaceName) {
    struct ifreq flagsRequest;
    if (!copy_interface_name(flagsRequest, interfaceName)) {
        return 0;
    }

    if (ioctl(fd, SIOCGIFFLAGS, &flagsRequest) != 0) {
        return 0;
    }

    if ((flagsRequest.ifr_flags & IFF_UP) == 0 ||
        (flagsRequest.ifr_flags & IFF_LOOPBACK) != 0) {
        return 0;
    }

    struct ifreq addressRequest;
    if (!copy_interface_name(addressRequest, interfaceName)) {
        return 0;
    }

    addressRequest.ifr_addr.sa_family = AF_INET;
    if (ioctl(fd, SIOCGIFADDR, &addressRequest) != 0) {
        return 0;
    }

    return reinterpret_cast<struct sockaddr_in*>(&addressRequest.ifr_addr)
        ->sin_addr.s_addr;
}

uint32_t get_first_non_loopback_ipv4_address(
    int fd, const char* const* preferredInterfaces,
    size_t preferredInterfaceCount) {
    if (preferredInterfaces != nullptr) {
        for (size_t i = 0; i < preferredInterfaceCount; i++) {
            uint32_t address =
                get_ipv4_address_for_interface(fd, preferredInterfaces[i]);
            if (address != 0) {
                return address;
            }
        }
    }

    struct ifconf interfaceConfig;
    char interfaceBuffer[4096];
    std::memset(&interfaceConfig, 0, sizeof(interfaceConfig));
    std::memset(interfaceBuffer, 0, sizeof(interfaceBuffer));

    interfaceConfig.ifc_len = sizeof(interfaceBuffer);
    interfaceConfig.ifc_buf = interfaceBuffer;
    if (ioctl(fd, SIOCGIFCONF, &interfaceConfig) != 0) {
        return 0;
    }

    for (char* cursor = interfaceBuffer;
         cursor + sizeof(struct ifreq) <=
         interfaceBuffer + interfaceConfig.ifc_len;
         cursor += sizeof(struct ifreq)) {
        const struct ifreq* entry =
            reinterpret_cast<const struct ifreq*>(cursor);
        uint32_t address = get_ipv4_address_for_interface(fd, entry->ifr_name);
        if (address != 0) {
            return address;
        }
    }

    return 0;
}
#endif
}

GameStreamClient::GameStreamClient() { start(); }

void GameStreamClient::start() {}

void GameStreamClient::stop() {
#ifndef MULTICAST_DISABLED
    cancel_find_hosts();
#endif
}

static uint32_t get_my_ip_address() {
    uint32_t address = 0;
#if defined(PLATFORM_ANDROID)
    int fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (fd < 0) {
        return 0;
    }

    const char* preferredInterfaces[] = {"wlan0", "eth0"};
    address = get_first_non_loopback_ipv4_address(
        fd, preferredInterfaces,
        sizeof(preferredInterfaces) / sizeof(preferredInterfaces[0]));
    close(fd);
#elif defined(__linux)
    int fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (fd < 0) {
        return 0;
    }

    address = get_first_non_loopback_ipv4_address(fd, nullptr, 0);
    close(fd);
#elif defined(PLATFORM_IOS) || defined(PLATFORM_TVOS) || defined(PLATFORM_VISIONOS)
    int fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (fd < 0) {
        return 0;
    }

    address = get_ipv4_address_for_interface(fd, "en0");
    close(fd);
#elif defined(__APPLE__)
    int fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (fd < 0) {
        return 0;
    }

    address = get_first_non_loopback_ipv4_address(fd, nullptr, 0);
    close(fd);
#elif defined(__SWITCH__)
    nifmGetCurrentIpAddress(&address);
#elif defined(PLATFORM_PSV)
    SceNetCtlInfo info{};
    const int result =
        sceNetCtlInetGetInfo(SCE_NETCTL_INFO_GET_IP_ADDRESS, &info);
    if (result < 0) {
        Logger::warning(
            "Vita host discovery could not obtain the local IP address: 0x{:08x}",
            static_cast<uint32_t>(result));
        return 0;
    }

    in_addr parsedAddress{};
    if (inet_pton(AF_INET, info.ip_address, &parsedAddress) != 1) {
        Logger::warning("Vita host discovery received an invalid local IP address: {}",
                        info.ip_address);
        return 0;
    }
    Logger::info("Vita host discovery local address: {}", info.ip_address);
    address = parsedAddress.s_addr;
#endif
    return address;
}

std::vector<std::string> GameStreamClient::host_addresses_for_find() {
    std::vector<std::string> addresses;

    uint32_t address = get_my_ip_address();
    bool isSucceed = address != 0;

    if (isSucceed) {
        uint32_t a = address & 0xFF;
        uint32_t b = (address >> 8) & 0xFF;
        uint32_t c = (address >> 16) & 0xFF;
        uint32_t d = (address >> 24) & 0xFF;

        for (int i = 0; i < 256; i++) {
            if (i == d) {
                continue;
            }
            addresses.push_back(std::to_string(a) + "." + std::to_string(b) +
                                "." + std::to_string(c) + "." +
                                std::to_string(i));
        }
    }
    return addresses;
}

std::string GameStreamClient::external_address_for_mdns(const std::string& address) {
    const auto localAddress = strip_ipv4_port(address);
    if (!localAddress.empty() && !is_ipv4_address(localAddress)) {
        return "";
    }

    unsigned int wanAddress = 0;
    const int err =
        LiFindExternalAddressIP4("stun.moonlight-stream.org", 3478, &wanAddress);
    if (err != 0) {
        Logger::error("Failed to get remote IPv4 address over STUN: {}", err);
        return "";
    }

    in_addr externalAddr{};
    externalAddr.s_addr = wanAddress;

    char addressBuffer[INET_ADDRSTRLEN] = {};
    if (inet_ntop(AF_INET, &externalAddr, addressBuffer, sizeof(addressBuffer)) == nullptr) {
        Logger::error("Failed to format remote IPv4 address returned by STUN");
        return "";
    }

    std::string externalAddress = addressBuffer;
    const auto portSuffix = ipv4_port_suffix(address);
    if (!portSuffix.empty()) {
        externalAddress += portSuffix;
    }

    return externalAddress;
}

bool GameStreamClient::can_find_host() {
#if defined(PLATFORM_IOS) || defined(PLATFORM_TVOS) || defined(PLATFORM_VISIONOS)
    return true;
#else
    return get_my_ip_address() != 0;
#endif
}

#ifndef MULTICAST_DISABLED
static std::atomic_uint64_t findHostsGeneration = 0;

struct MdnsSearchContext {
    std::string foundHost;
};

std::string get_ip_str(const struct sockaddr *addr)
{
    char addrStr[INET6_ADDRSTRLEN];
    if (addr->sa_family == AF_INET) {
        inet_ntop(addr->sa_family, &((struct sockaddr_in*)addr)->sin_addr, addrStr, sizeof(addrStr));
        unsigned short port = htons(((struct sockaddr_in*)addr)->sin_port);
        return fmt::format("{}", addrStr);
    }
    else {
        struct sockaddr_in6* sin6 = (struct sockaddr_in6*)addr;
        inet_ntop(addr->sa_family, &sin6->sin6_addr, addrStr, sizeof(addrStr));
        unsigned short port = ntohs(((struct sockaddr_in6*)addr)->sin6_port);
        if (sin6->sin6_scope_id != 0) {
            // Link-local addresses with scope IDs are special
            return fmt::format("{}{}", addrStr, sin6->sin6_scope_id);
        }
        else {
            return fmt::format("{}", addrStr);
        }
    }
}

static int mdns_discovery_callback(int sock, const struct sockaddr* from, size_t addrlen,
                                   mdns_entry_type_t entry, uint16_t query_id, uint16_t type,
                                   uint16_t rclass, uint32_t ttl, const void* data, size_t size,
                                   size_t offset, size_t length, size_t record_offset,
                                   size_t record_length, void* user_data)
{
    auto* context = static_cast<MdnsSearchContext*>(user_data);
    if (type == MDNS_RECORDTYPE_A) {
        context->foundHost = get_ip_str(from);
    }
    return 0;
}

void GameStreamClient::find_hosts(ServerCallback<std::vector<Host>>& callback) {
    const uint64_t generation = ++findHostsGeneration;
    brls::async([callback, generation] {
        auto isCancelled = [generation]() {
            return generation != findHostsGeneration.load();
        };

        std::vector<Host> foundHosts;
        MdnsSearchContext searchContext;
        size_t capacity = 2048;
        std::vector<uint8_t> buffer(capacity);
        size_t records;

        int sock = mdns_socket_open_ipv4(nullptr);
        if (sock < 0) {
            return;
        }

        auto closeSocket = [&sock]() {
            if (sock >= 0) {
                mdns_socket_close(sock);
                sock = -1;
            }
        };

        if (isCancelled()) {
            closeSocket();
            return;
        }

        if (mdns_query_send(sock, MDNS_RECORDTYPE_PTR,
                        MDNS_STRING_CONST("_nvstream._tcp.local"),
                        buffer.data(), capacity, 0)) {
            closeSocket();
            brls::sync([callback, generation] {
                if (generation != findHostsGeneration.load()) {
                    return;
                }

                callback(GSResult<std::vector<Host>>::failure(
                        "error/unknown_error"_i18n));
            });
            return;
        }

        int empty_cnt = 0;
        while (!isCancelled()) {
            searchContext.foundHost.clear();
            records = mdns_query_recv(sock, buffer.data(), capacity, mdns_discovery_callback, &searchContext, 0);
            if (isCancelled()) {
                break;
            }

            if (records == 0) {
                empty_cnt++;
            } else {
                empty_cnt = 0;

                if (searchContext.foundHost.empty()) {
                    continue;
                }

                SERVER_DATA server_data;

                int status = gs_init(&server_data, searchContext.foundHost);
                if (status == GS_OK) {
                    Host host;
                    host.address = searchContext.foundHost;
                    host.remoteAddress =
                        GameStreamClient::external_address_for_mdns(host.address);
                    host.hostname = server_data.hostname;
                    host.mac = server_data.mac;
                    merge_discovered_host(foundHosts, host);

                    auto hostsSnapshot = foundHosts;

                    brls::sync([callback, hostsSnapshot, generation] {
                        if (generation != findHostsGeneration.load()) {
                            return;
                        }

                        callback(GSResult<std::vector<Host>>::success(hostsSnapshot));
                    });
                }
            }
            // wait 30sec after last receive
            if (empty_cnt >= 10) {
                break;
            }

            retro_sleep(500);
        }

        closeSocket();
    });
}

void GameStreamClient::cancel_find_hosts() {
    ++findHostsGeneration;
}
#endif

bool GameStreamClient::can_wake_up_host(const Host& host) {
    return WakeOnLanManager::can_wake_up_host(host);
}

void GameStreamClient::wake_up_host(const Host& host,
                                    ServerCallback<bool>& callback) {
    const auto key = host_key(host);
    const auto revision = instance().m_routeRevisions[key];
    brls::async([host, callback, key, revision] {
        auto result = WakeOnLanManager::wake_up_host(host);
        if (!result.isSuccess()) {
            brls::sync([callback, result] { callback(result); });
            return;
        }

        std::string connectedAddress;
        std::string error;
        SERVER_DATA connectedServer{};

        for (int attempt = 0; attempt < WAKE_POLL_ATTEMPTS; attempt++) {
            if (connect_to_addresses_sync(host.connection_addresses(),
                                          host.serverCert, connectedAddress,
                                          connectedServer, error, host.mac) == GS_OK) {
                brls::sync([callback, key, revision, connectedAddress, connectedServer] {
                    auto& client = GameStreamClient::instance();
                    if (client.m_routeRevisions[key] != revision) {
                        callback(GSResult<bool>::failure("", GS_CANCELLED));
                        return;
                    }
                    client.cache_server_data(connectedAddress, connectedServer);
                    client.m_active_addresses[key] = connectedAddress;
                    callback(GSResult<bool>::success(true));
                });
                return;
            }

            if (attempt + 1 < WAKE_POLL_ATTEMPTS) {
                std::this_thread::sleep_for(WAKE_POLL_INTERVAL);
            }
        }

        brls::sync([callback, error] {
            callback(GSResult<bool>::failure(
                error.empty() ? "Host did not come online after wake signal"
                              : error));
        });
    });
}

void GameStreamClient::cache_server_data(const std::string& address,
                                         const SERVER_DATA& data) {
    auto& cached = m_server_data[address];
#if defined(PLATFORM_SWITCH) && !defined(PLATFORM_SWITCH2)
    SERVER_DATA refreshed = data;
    refreshed.inheritDisplay(cached);
    cached = std::move(refreshed);
#else
    cached = data;
#endif
    rebind_server_info(cached);
#if !defined(PLATFORM_SWITCH) || defined(PLATFORM_SWITCH2)
    if (!data.mac.empty()) {
        m_active_addresses["mac:" + data.mac] = address;
    }
#endif
}

void GameStreamClient::connect_to_addresses(
    const std::vector<std::string>& addresses, const std::string& activeKey,
    const std::string& serverCert, ServerCallback<SERVER_DATA>& callback,
    const std::string& savedMac, bool remember) {
    if (std::none_of(addresses.begin(), addresses.end(),
                     [](const std::string& address) {
                         return !address.empty();
                     })) {
        callback(GSResult<SERVER_DATA>::failure("Address is Empty"));
        return;
    }

    const auto revision = m_routeRevisions[activeKey];
    brls::async([this, addresses, activeKey, serverCert, callback, savedMac, revision, remember] {
        std::string connectedAddress;
        std::string error;
        SERVER_DATA connectedServer{};
        int status = connect_to_addresses_sync(addresses, serverCert,
                                               connectedAddress,
                                               connectedServer, error, savedMac);

        brls::sync([this, callback, activeKey, connectedAddress,
                    connectedServer, error, status, revision, remember] {
            if (m_routeRevisions[activeKey] != revision) {
                callback(GSResult<SERVER_DATA>::failure("", GS_CANCELLED));
                return;
            }
            if (connectedAddress.empty()) {
                callback(GSResult<SERVER_DATA>::failure(
                    status == GS_CERT_MISMATCH ? "host/cert_changed"_i18n
                                               : error,
                    status));
                return;
            }

            cache_server_data(connectedAddress, connectedServer);
            if (remember && !activeKey.empty()) {
                m_active_addresses[activeKey] = connectedAddress;
            }

            callback(
                GSResult<SERVER_DATA>::success(m_server_data[connectedAddress]));
        });
    });
}

void GameStreamClient::connect(const std::string& address,
                               ServerCallback<SERVER_DATA>& callback) {
    connect_to_addresses({address}, "", "", callback);
}

std::string GameStreamClient::active_address(const Host& host) const {
    if (const auto it = m_active_addresses.find(host_key(host));
        it != m_active_addresses.end() && !it->second.empty()) {
#if defined(PLATFORM_SWITCH) && !defined(PLATFORM_SWITCH2)
        if (!host.sessionAddress.empty() || !host.has_address(it->second))
            return host.preferred_address();
#endif
        return it->second;
    }

    return host.preferred_address();
}

void GameStreamClient::connect(const Host& host,
                               ServerCallback<SERVER_DATA>& callback) {
#if defined(PLATFORM_SWITCH) && !defined(PLATFORM_SWITCH2)
    const auto addresses = host.connection_addresses(active_address(host));
    // A manual trip must not become the next automatic route.
    const bool remember = host.sessionAddress.empty();
#else
    const auto addresses = host.connection_addresses();
    const bool remember = true;
#endif
    connect_to_addresses(addresses, host_key(host), host.serverCert, callback, host.mac, remember);
}

void GameStreamClient::connect_for_pairing(const Host& host,
                                            ServerCallback<SERVER_DATA>& callback) {
    connect_to_addresses(host.connection_addresses(), host_key(host), host.serverCert, callback);
}

#if defined(PLATFORM_SWITCH) && !defined(PLATFORM_SWITCH2)
void GameStreamClient::check_route(const Host& host, const std::string& endpoint,
                                    ServerCallback<SERVER_DATA>& callback) {
    // Check only addresses belonging to this PC. Availability checks do not
    // overwrite the active stream, its display choice, or the automatic route.
    if (!host.has_address(endpoint)) {
        callback(GSResult<SERVER_DATA>::failure("", GS_INVALID));
        return;
    }
    brls::async([host, endpoint, callback] {
        std::string connected, error;
        SERVER_DATA server{};
        const int code = connect_to_addresses_sync({endpoint}, host.serverCert,
            connected, server, error, host.mac);
        brls::sync([callback, server, code, error] {
            if (code == GS_OK) callback(GSResult<SERVER_DATA>::success(server));
            else callback(GSResult<SERVER_DATA>::failure(error, code));
        });
    });
}

void GameStreamClient::remember_route(const Host& host, const std::string& endpoint) {
    if (host.sessionAddress.empty() && host.has_address(endpoint))
        m_active_addresses[host_key(host)] = endpoint;
}
#endif

void GameStreamClient::forget_routes(const Host& host) {
    // A worker may still be checking the old IP when a tab is edited or
    // deleted. Its eventual callback must not repopulate the route cache.
    const auto key = host_key(host);
    ++m_routeRevisions[key];
    m_active_addresses.erase(key);
#if defined(PLATFORM_SWITCH) && !defined(PLATFORM_SWITCH2)
    for (const auto& endpoint : host.saved_addresses())
        m_server_data.erase(endpoint);
#endif
}

static std::string pair_error(int status, const std::string& detail) {
    switch (status) {
    case GS_PAIR_WRONG_PIN:
        return "add_host/pair_wrong_pin"_i18n;
    case GS_PAIR_IN_PROGRESS:
        return "add_host/pair_in_progress"_i18n;
    case GS_TIMEOUT:
        return "add_host/pair_timeout"_i18n;
    default:
        return detail;
    }
}

void GameStreamClient::pair(const std::string& address, const std::string& pin,
                            ServerCallback<bool>& callback) {
    auto cancelled = std::make_shared<std::atomic_bool>(false);
    m_pair_cancelled = cancelled;

    with_cached_server_data<bool>(
        address, "Firstly call connect()...", callback,
        [this, address, pin, cancelled](const std::shared_ptr<SERVER_DATA>& server,
                                        ServerCallback<bool>& callback) {
            const auto previousPin = server->pinnedKey;
            int status = gs_pair(server.get(), (char*)pin.c_str(), cancelled.get());
            const auto detail = status == GS_OK ? std::string{} : gs_error();
            brls::sync([this, address, server, previousPin, cancelled, callback, status, detail] {
                const auto it = m_server_data.find(address);
                if (status != GS_OK) {
                    callback(GSResult<bool>::failure(pair_error(status, detail), status));
                    return;
                }
                if (cancelled != m_pair_cancelled || cancelled->load() || it == m_server_data.end() ||
                    it->second.pinnedKey != previousPin || it->second.httpsPort != server->httpsPort) {
                    callback(GSResult<bool>::failure("", GS_CANCELLED));
                    return;
                }
                it->second.serverCert = server->serverCert;
                it->second.pinnedKey = server->pinnedKey;
                it->second.paired = server->paired;
                callback(GSResult<bool>::success(true));
            });
        });
}

void GameStreamClient::pair(const Host& host, const std::string& pin,
                            ServerCallback<bool>& callback) {
    pair(active_address(host), pin, callback);
}

void GameStreamClient::cancel_pair() {
    if (m_pair_cancelled) {
        m_pair_cancelled->store(true);
    }
}

void GameStreamClient::applist(const std::string& address,
                               ServerCallback<AppInfoList>& callback) {
    with_cached_server_data<AppInfoList>(
        address, "Firstly call connect() & pair()...", callback,
        [](const std::shared_ptr<SERVER_DATA>& server, ServerCallback<AppInfoList>& callback) {
            PAPP_LIST list;

            int status = gs_applist(server.get(), &list);
            if (status != CURLE_OK) {
#if defined(PLATFORM_SWITCH) && !defined(PLATFORM_SWITCH2)
                const int failure = status;
#else
                const int failure = GS_FAILED;
#endif
                brls::sync([callback, error = gs_error(), failure] {
                    callback(GSResult<AppInfoList>::failure(error, failure));
                });
                return;
            }

            AppInfoList app_list;

            while (list) {
                std::string name = list->name ? list->name : "";
                int id = list->id;
                AppInfo info;
                info.name = name;
                info.app_id = id;
#if defined(PLATFORM_SWITCH) && !defined(PLATFORM_SWITCH2)
                info.menuKnown = true;
                if (list->commands) {
                    info.commands = foundation::parseCommands(list->commands);
                    free(list->commands);
                }
#endif
                app_list.push_back(info);
                auto* previous = list;
                list = list->next;
                free(previous->name);
                free(previous);
            }

            std::sort(app_list.begin(), app_list.end(),
                      [](const AppInfo& a, const AppInfo& b) {
                          return a.name < b.name;
                      });

            brls::sync([app_list, callback] {
                callback(GSResult<AppInfoList>::success(app_list));
            });
        });
}

void GameStreamClient::applist(const Host& host,
                               ServerCallback<AppInfoList>& callback) {
    applist(active_address(host), callback);
}

void GameStreamClient::app_boxart(const std::string& address, int app_id,
                                  ServerCallback<Data>& callback) {
    with_cached_server_data<Data>(
        address, "Firstly call connect() & pair()...", callback,
        [app_id](const std::shared_ptr<SERVER_DATA>& server, ServerCallback<Data>& callback) {
            Data data;
            const auto result = gs_app_boxart(server.get(), app_id, &data) == GS_OK
                                  ? GSResult<Data>::success(data)
                                  : GSResult<Data>::failure(gs_error());
            brls::sync([callback, result] { callback(result); });
        });
}

void GameStreamClient::app_boxart(const Host& host, int app_id,
                                  ServerCallback<Data>& callback) {
    app_boxart(active_address(host), app_id, callback);
}

std::shared_ptr<SERVER_DATA> GameStreamClient::streamServer(const std::string& address) const {
    const auto it = m_server_data.find(address);
    if (it == m_server_data.end()) return {};
    auto copy = std::make_shared<SERVER_DATA>(it->second);
    rebind_server_info(*copy);
    return copy;
}

void GameStreamClient::start(const std::string& address,
                             STREAM_CONFIGURATION config, int app_id,
                             ServerCallback<STREAM_CONFIGURATION>& callback,
                             std::function<bool()> cancelled) {
    using Result = GSResult<STREAM_CONFIGURATION>;
    const auto generation = ++m_startGeneration;
    const auto server = streamServer(address);
    if (!server) {
        callback(Result::failure("Firstly call connect() & pair()..."));
        return;
    }

    // A launch can finish after a reconnect. Keep the HTTP worker away from
    // the shared cache, including the borrowed pointers in SERVER_INFORMATION.
    const bool sops = Settings::instance().sops();
    const bool audio = Settings::instance().play_audio();
    brls::async([this, address, server, config, app_id, sops, audio, generation,
                 cancelled, callback]() mutable {
        const int status = cancelled && cancelled() ? GS_CANCELLED :
            gs_start_app(server.get(), &config, app_id, sops, audio, 0x1);
        const auto error = status == GS_OK || status == GS_CANCELLED ? std::string{} : gs_error();
        brls::sync([this, address, server, config, generation, cancelled, callback, status, error] {
            const auto it = m_server_data.find(address);
            if (generation != m_startGeneration || (cancelled && cancelled()) ||
                it == m_server_data.end() || it->second.pinnedKey != server->pinnedKey ||
                it->second.httpsPort != server->httpsPort) {
                callback(Result::failure("", GS_CANCELLED));
                return;
            }
            if (status != GS_OK) {
                callback(Result::failure(error, status));
                return;
            }
            // Preserve unrelated display and probe updates from the UI.
            auto& cached = it->second;
            cached.currentGame = server->currentGame;
            cached.sessionUrl = server->sessionUrl;
            cached.serverInfo.rtspSessionUrl = cached.sessionUrl ? cached.sessionUrl->c_str() : nullptr;
#if defined(PLATFORM_SWITCH) && !defined(PLATFORM_SWITCH2)
            cached.bitrateClient = server->bitrateClient;
            cached.abrCapabilities = server->abrCapabilities;
#endif
            callback(Result::success(config));
        });
    });
}

void GameStreamClient::start(const Host& host, STREAM_CONFIGURATION config,
                             int app_id,
                             ServerCallback<STREAM_CONFIGURATION>& callback) {
    start(active_address(host), config, app_id, callback);
}

void GameStreamClient::quit(const std::string& address,
                            ServerCallback<bool>& callback) {
    const auto it = m_server_data.find(address);
    if (it == m_server_data.end()) {
        callback(GSResult<bool>::failure("Firstly call connect() & pair()..."));
        return;
    }
#if defined(PLATFORM_SWITCH) && !defined(PLATFORM_SWITCH2)
    const auto request = m_quitRefresh.begin(it->second);
    auto done = [this, request, callback](const GSResult<bool>& result) {
        if (!result.isSuccess()) m_quitRefresh.failed(request);
        callback(result);
    };
#else
    auto done = callback;
#endif
    // The app list may refresh the cache while /cancel is still in flight.
    brls::async([server = it->second, done]() mutable {
        rebind_server_info(server);
        const auto result = gs_quit_app(&server) == GS_OK
                                ? GSResult<bool>::success(true)
                                : GSResult<bool>::failure(gs_error());
        brls::sync([done, result] { done(result); });
    });
}

void GameStreamClient::quit(const Host& host,
                            ServerCallback<bool>& callback) {
    quit(active_address(host), callback);
}
