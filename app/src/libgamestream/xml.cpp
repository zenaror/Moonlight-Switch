/*
 * This file is part of Moonlight Embedded.
 *
 * Copyright (C) 2015 Iwan Timmer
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

#include "xml.h"
#include "client.h"
#include "errors.h"

#include <expat.h>
#include <cerrno>
#include <climits>
#include <cstdlib>
#include <string.h>

#define STATUS_OK 200

struct xml_query {
    char* memory;
    size_t size;
    int start;
    void* data;
    bool failed = false;
#if defined(PLATFORM_SWITCH) && !defined(PLATFORM_SWITCH2)
    int depth = 0;
    bool inApp = false, hasId = false, ambiguous = false;
#endif
};

static void XMLCALL _xml_start_element(void* userData, const char* name,
                                       const char** atts) {
    struct xml_query* search = (struct xml_query*)userData;
    if (strcmp((const char*)search->data, name) == 0) {
        search->start++;
    }
}

static void XMLCALL _xml_end_element(void* userData, const char* name) {
    struct xml_query* search = (struct xml_query*)userData;
    if (strcmp((const char*)search->data, name) == 0) {
        search->start--;
    }
}

static void XMLCALL _xml_start_applist_element(void* userData, const char* name,
                                               const char** atts) {
    struct xml_query* search = (struct xml_query*)userData;
    if (search->failed) return;
#if defined(PLATFORM_SWITCH) && !defined(PLATFORM_SWITCH2)
    // Only direct children of the current App can describe its menu.
    ++search->depth;
    if (search->depth == 2 && !strcmp("App", name)) {
        search->inApp = true;
        search->hasId = search->ambiguous = false;
    } else if (!search->inApp || search->depth != 3) {
        if (search->start) search->ambiguous = true;
        return;
    } else if (!strcmp("App", name)) {
        search->ambiguous = true;
        return;
    }
#endif
    if (strcmp("App", name) == 0) {
        PAPP_LIST app = (PAPP_LIST)malloc(sizeof(APP_LIST));
        if (app == NULL) {
            search->failed = true;
            return;
        }

#if defined(PLATFORM_SWITCH) && !defined(PLATFORM_SWITCH2)
        app->commands = nullptr;
#endif
        app->id = 0;
        app->name = NULL;
        app->next = (PAPP_LIST)search->data;
        search->data = app;
    } else if (strcmp("ID", name) == 0 || strcmp("AppTitle", name) == 0
#if defined(PLATFORM_SWITCH) && !defined(PLATFORM_SWITCH2)
               || strcmp("SuperCmds", name) == 0
#endif
    ) {
        free(search->memory);
        search->memory = (char*)calloc(1, 1);
        if (!search->memory) search->failed = true;
        search->size = 0;
        search->start = 1;
    }
}

static void XMLCALL _xml_end_applist_element(void* userData, const char* name) {
    struct xml_query* search = (struct xml_query*)userData;
#if defined(PLATFORM_SWITCH) && !defined(PLATFORM_SWITCH2)
    if (search->failed) return;
    const int depth = search->depth--;
    if (depth == 2 && search->inApp) {
        auto* app = static_cast<PAPP_LIST>(search->data);
        if (search->ambiguous || !search->hasId) {
            free(app->commands);
            app->commands = nullptr;
        }
        search->inApp = false;
    }
    if (depth != 3 || !search->inApp) return;
#endif
    if (search->start && !search->failed) {
        PAPP_LIST list = (PAPP_LIST)search->data;
        if (list == NULL)
            return;

        if (strcmp("ID", name) == 0) {
#if defined(PLATFORM_SWITCH) && !defined(PLATFORM_SWITCH2)
            char* end = nullptr;
            errno = 0;
            const long id = std::strtol(search->memory, &end, 10);
            if (search->hasId || errno == ERANGE || id < INT_MIN || id > INT_MAX ||
                end == search->memory || end[strspn(end, " \t\r\n")] != '\0') {
                search->ambiguous = true;
            } else {
                list->id = static_cast<int>(id);
                search->hasId = true;
            }
#else
            list->id = atoi(search->memory);
#endif
            free(search->memory);
        } else if (strcmp("AppTitle", name) == 0) {
            free(list->name);
            list->name = search->memory;
#if defined(PLATFORM_SWITCH) && !defined(PLATFORM_SWITCH2)
        } else if (strcmp("SuperCmds", name) == 0) {
            if (list->commands) search->ambiguous = true;
            free(list->commands);
            list->commands = search->memory;
#endif
        } else {
            free(search->memory);
        }
        search->memory = nullptr;
        search->start = 0;
    }
}

static void XMLCALL _xml_start_status_element(void* userData, const char* name,
                                              const char** atts) {
    if (strcmp("root", name) == 0) {
        int* status = (int*)userData;
        for (int i = 0; atts[i]; i += 2) {
            if (strcmp("status_code", atts[i]) == 0) {
                *status = atoi(atts[i + 1]);
            } else if (*status != STATUS_OK &&
                       strcmp("status_message", atts[i]) == 0) {
                gs_set_error(atts[i + 1]);
            }
        }
    }
}

static void XMLCALL _xml_end_status_element(void* userData, const char* name) {}

static void XMLCALL _xml_write_data(void* userData, const XML_Char* s,
                                    int len) {
    struct xml_query* search = (struct xml_query*)userData;
    if (search->start > 0 && !search->failed) {
        auto* bytes = (char*)realloc(search->memory, search->size + len + 1);
        if (!bytes) {
            search->failed = true;
            return;
        }
        search->memory = bytes;

        memcpy(&(search->memory[search->size]), s, len);
        search->size += len;
        search->memory[search->size] = 0;
    }
}


int xml_search(const Data& data, const std::string node, int* result) {
    std::string text;
    const int status = xml_search(data, node, &text);
    if (status != GS_OK) return status;
    char* end = nullptr;
    errno = 0;
    const long value = std::strtol(text.c_str(), &end, 10);
    if (end == text.c_str() || errno == ERANGE || value < INT_MIN || value > INT_MAX ||
        end[strspn(end, " \t\r\n")] != '\0') return GS_INVALID;
    *result = static_cast<int>(value);
    return GS_OK;
}

int xml_search(const Data& data, const std::string node, std::string* result) {
    struct xml_query search;
    search.data = (void*)node.c_str();
    search.start = 0;
    search.memory = (char*)calloc(1, 1);
    search.size = 0;

    XML_Parser parser = XML_ParserCreate("UTF-8");
    if (!parser) {
        free(search.memory);
        return GS_OUT_OF_MEMORY;
    }
    XML_SetUserData(parser, &search);
    XML_SetElementHandler(parser, _xml_start_element, _xml_end_element);
    XML_SetCharacterDataHandler(parser, _xml_write_data);

    if (!XML_Parse(parser, (const char*)data.bytes(), (int)data.size(), 1)) {
        XML_Error code = XML_GetErrorCode(parser);
        gs_set_error(XML_ErrorString(code));
        XML_ParserFree(parser);
        free(search.memory);
        return GS_INVALID;
    } else if (search.failed || !search.memory) {
        XML_ParserFree(parser);
        free(search.memory);
        return GS_OUT_OF_MEMORY;
    }

    XML_ParserFree(parser);
    *result = std::string(search.memory);
    free(search.memory);
    return GS_OK;
}

int xml_applist(const Data& data, PAPP_LIST* app_list) {
    *app_list = nullptr;
    struct xml_query query;
    query.memory = nullptr;
    query.size = 0;
    query.start = 0;
    query.data = NULL;

    XML_Parser parser = XML_ParserCreate("UTF-8");
    if (!parser) return GS_OUT_OF_MEMORY;
    XML_SetUserData(parser, &query);
    XML_SetElementHandler(parser, _xml_start_applist_element,
                          _xml_end_applist_element);
    XML_SetCharacterDataHandler(parser, _xml_write_data);

    const bool valid = XML_Parse(parser, (const char*)data.bytes(), (int)data.size(), 1) == XML_STATUS_OK;
    if (!valid) gs_set_error(XML_ErrorString(XML_GetErrorCode(parser)));
    XML_ParserFree(parser);
    free(query.memory);
    if (!valid || query.failed) {
        // A truncated response can already own several apps plus menu data.
        PAPP_LIST list = (PAPP_LIST)query.data;
        while (list) {
            auto* app = list;
            list = app->next;
            free(app->name);
#if defined(PLATFORM_SWITCH) && !defined(PLATFORM_SWITCH2)
            free(app->commands);
#endif
            free(app);
        }
        return query.failed ? GS_OUT_OF_MEMORY : GS_INVALID;
    }
    *app_list = (PAPP_LIST)query.data;
    return GS_OK;
}

int xml_status(const Data& data) {
    int status = 0;
    XML_Parser parser = XML_ParserCreate("UTF-8");
    if (!parser) return GS_OUT_OF_MEMORY;
    XML_SetUserData(parser, &status);
    XML_SetElementHandler(parser, _xml_start_status_element,
                          _xml_end_status_element);

    if (!XML_Parse(parser, (const char*)data.bytes(), (int)data.size(), 1)) {
        XML_Error code = XML_GetErrorCode(parser);
        gs_set_error(XML_ErrorString(code));
        XML_ParserFree(parser);
        return GS_INVALID;
    }

    XML_ParserFree(parser);
    return status == STATUS_OK ? GS_OK : GS_ERROR;
}
