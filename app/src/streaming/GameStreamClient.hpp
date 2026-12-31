#include "Data.hpp"
#include "Singleton.hpp"
#include "Settings.hpp"
#include "client.h"
#include "errors.h"
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#pragma once

template <typename T> struct GSResult {
  public:
    static GSResult success(T value) { return result(value, "", true); }

    static GSResult failure(std::string error, int code = GS_FAILED) {
        GSResult failed = result(T(), error, false);
        failed._code = code;
        return failed;
    }

    [[nodiscard]] bool isSuccess() const { return _isSuccess; }

    T value() const { return _value; }

    [[nodiscard]] std::string error() const { return _error; }

    [[nodiscard]] int code() const { return _code; }

  private:
    static GSResult result(T value, const std::string& error, bool isSuccess) {
        GSResult result;
        result._value = value;
        result._error = error;
        result._isSuccess = isSuccess;
        return result;
    }

    T _value;
    std::string _error;
    int _code = GS_OK;
    bool _isSuccess = false;
};

template <class T>
using ServerCallback = const std::function<void(GSResult<T>)>;

//struct Host;

#if defined(PLATFORM_SWITCH) && !defined(PLATFORM_SWITCH2)
#include "../foundation/Commands.hpp"
#include "switch/QuitRefresh.hpp"
#endif
struct AppInfo {
    std::string name;
    int app_id;
#if defined(PLATFORM_SWITCH) && !defined(PLATFORM_SWITCH2)
    std::vector<foundation::Command> commands;
    bool menuKnown = false;
#endif
};

using AppInfoList = std::vector<AppInfo>;

class GameStreamClient : public Singleton<GameStreamClient> {
  public:
    SERVER_DATA server_data(const std::string& address) {
        return m_server_data[address];
    }
    SERVER_DATA server_data(const Host& host) {
        return server_data(active_address(host));
    }

    [[nodiscard]] std::string active_address(const Host& host) const;

    std::shared_ptr<SERVER_DATA> streamServer(const std::string& address) const;
#if defined(PLATFORM_SWITCH) && !defined(PLATFORM_SWITCH2)
    // Browsing favorites must not insert an empty server into the cache.
    const SERVER_DATA* cachedServer(const Host& host) const {
        auto it = m_server_data.find(active_address(host));
        return it == m_server_data.end() ? nullptr : &it->second;
    }
    void selectDisplay(const Host& host, const std::string& query) {
        auto it = m_server_data.find(active_address(host));
        if (it != m_server_data.end() && it->second.displaySupport)
            it->second.displayQuery = query;
    }
    int quitRefreshDelay(const SERVER_DATA& server) {
        return m_quitRefresh.delayMs(server);
    }
    void setProbeAvailable(const Host& host, const std::string& pc,
                           const std::string& route, bool available) {
        auto it = m_server_data.find(active_address(host));
        if (it != m_server_data.end() && it->second.foundationCandidate &&
            it->second.profileId == pc && it->second.route() == route)
            it->second.probeAvailable = available;
    }
#endif
    GameStreamClient();

    void start();
    void stop();

    static std::vector<std::string> host_addresses_for_find();
    static std::string external_address_for_mdns(const std::string& address = "");

    static bool can_find_host();
    static void find_hosts(ServerCallback<std::vector<Host>>& callback);
    static void cancel_find_hosts();

    static bool can_wake_up_host(const Host& host);
    static void wake_up_host(const Host& host, ServerCallback<bool>& callback);

    void connect(const std::string& address,
                 ServerCallback<SERVER_DATA>& callback);
    void connect(const Host& host, ServerCallback<SERVER_DATA>& callback);
    void connect_for_pairing(const Host& host, ServerCallback<SERVER_DATA>& callback);
    void forget_routes(const Host& host);
#if defined(PLATFORM_SWITCH) && !defined(PLATFORM_SWITCH2)
    void check_route(const Host& host, const std::string& endpoint,
                     ServerCallback<SERVER_DATA>& callback);
    void remember_route(const Host& host, const std::string& endpoint);
#endif
    void pair(const std::string& address, const std::string& pin,
              ServerCallback<bool>& callback);
    void pair(const Host& host, const std::string& pin,
              ServerCallback<bool>& callback);
    void cancel_pair();
    void applist(const std::string& address,
                 ServerCallback<AppInfoList>& callback);
    void applist(const Host& host, ServerCallback<AppInfoList>& callback);
    void app_boxart(const std::string& address, int app_id,
                    ServerCallback<Data>& callback);
    void app_boxart(const Host& host, int app_id,
                    ServerCallback<Data>& callback);
    void start(const std::string& address, STREAM_CONFIGURATION config,
               int app_id, ServerCallback<STREAM_CONFIGURATION>& callback,
               std::function<bool()> cancelled = {});
    void start(const Host& host, STREAM_CONFIGURATION config,
               int app_id, ServerCallback<STREAM_CONFIGURATION>& callback);
    void quit(const std::string& address, ServerCallback<bool>& callback);
    void quit(const Host& host, ServerCallback<bool>& callback);

  private:
    template <typename T, typename Worker>
    void with_cached_server_data(const std::string& address,
                                 const std::string& missingError,
                                 ServerCallback<T>& callback,
                                 Worker&& worker) {
        auto server = streamServer(address);
        if (!server) {
            callback(GSResult<T>::failure(missingError));
            return;
        }

        brls::async([server, callback,
                     worker = std::forward<Worker>(worker)]() mutable {
            worker(server, callback);
        });
    }

    void cache_server_data(const std::string& address, const SERVER_DATA& data);
    void connect_to_addresses(const std::vector<std::string>& addresses,
                              const std::string& activeKey,
                              const std::string& serverCert,
                              ServerCallback<SERVER_DATA>& callback,
                              const std::string& savedMac = {}, bool remember = true);

    std::map<std::string, SERVER_DATA> m_server_data;
#if defined(PLATFORM_SWITCH) && !defined(PLATFORM_SWITCH2)
    game::QuitRefresh m_quitRefresh;
#endif
    std::map<std::string, std::string> m_active_addresses;
    std::map<std::string, uint64_t> m_routeRevisions;
    std::shared_ptr<std::atomic_bool> m_pair_cancelled;
    uint64_t m_startGeneration = 0;
};
