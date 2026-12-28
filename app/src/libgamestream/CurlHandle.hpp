#pragma once
#include <curl/curl.h>

CURL* makeCurl();
void freeCurl(CURL* curl);
