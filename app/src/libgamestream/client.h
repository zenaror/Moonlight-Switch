/*
 * This file is part of Moonlight Embedded.
 *
 * Copyright (C) 2015-2017 Iwan Timmer
 *
 * Moonlight is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 3 of the License, or
 * (at your option) any later version.
 *
 * Moonlight is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with Moonlight; if not, see <http://www.gnu.org/licenses/>.
 */

#pragma once

#include "Data.hpp"
#include "xml.h"
#include <Limelight.h>
#include <atomic>
#include <memory>
#include <stdbool.h>
#if defined(PLATFORM_SWITCH) && !defined(PLATFORM_SWITCH2)
#include "../foundation/Bitrate.hpp"
#endif

#define MIN_SUPPORTED_GFE_VERSION 3
#define MAX_SUPPORTED_GFE_VERSION 7

typedef struct _SERVER_DATA {
    std::string address;
    std::string serverInfoAppVersion;
    std::string serverInfoGfeVersion;
    std::string mac;
    std::string gpuType;
    bool paired;
    bool supports4K;
    int currentGame;
    int serverMajorVersion;
    std::string gsVersion;
    std::string hostname;
    SERVER_INFORMATION serverInfo;
    unsigned short httpPort;
    unsigned short httpsPort;
    std::string serverCert;
    std::string pinnedKey;
    // common-c borrows the URL while starting the connection. A copy of
    // SERVER_DATA must keep its URL alive even if the cache is refreshed.
    std::shared_ptr<const std::string> sessionUrl;
#if defined(PLATFORM_SWITCH) && !defined(PLATFORM_SWITCH2)
    enum class Software { GameStream, Sunshine, Foundation, Compatible, Prospero };
    Software software = Software::GameStream;
    bool pairedHttps = false;
    bool displaySupport = false;
    std::string displayQuery;
    bool foundationCandidate = false;
    std::string profileId;
    bool probeAvailable = false;
    std::string route() const {
        return "https://" + address + ":" + std::to_string(httpsPort);
    }
    std::string bitrateClient;
    foundation::AbrCapabilities abrCapabilities;

    // StreamingView refreshes /serverinfo after the user picks a display.
    // Only the display choice may survive that refresh, never a session ID.
    void inheritDisplay(const _SERVER_DATA& previous) {
        if (paired && foundationCandidate && displaySupport &&
            previous.paired && previous.foundationCandidate && previous.displaySupport &&
            !address.empty() && address == previous.address &&
            httpsPort == previous.httpsPort && pinnedKey == previous.pinnedKey &&
            mac == previous.mac && hostname == previous.hostname)
            displayQuery = previous.displayQuery;
    }
#endif
    bool isSunshine();
} SERVER_DATA, *PSERVER_DATA;

void gs_set_error(std::string error);
std::string gs_error();

int gs_init(PSERVER_DATA server, const std::string address,
            const std::string& serverCert = "");
int gs_app_boxart(PSERVER_DATA server, int app_id, Data* out);
int gs_start_app(PSERVER_DATA server, PSTREAM_CONFIGURATION config, int appId, bool sops, bool localaudio, int gamepad_mask);
int gs_applist(PSERVER_DATA server, PAPP_LIST* app_list);
int gs_unpair(PSERVER_DATA server);
int gs_pair(PSERVER_DATA server, char* pin, const std::atomic_bool* cancelled = nullptr);
int gs_quit_app(PSERVER_DATA server);
