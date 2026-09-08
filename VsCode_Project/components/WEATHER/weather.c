#include "weather.h"
#include "esp_log.h"
#include "cJSON.h"
#include "esp_http_client.h"
#include "esp_netif.h"
#include "lwip/dns.h"
#include "esp_crt_bundle.h"
#include <ctype.h>
#include "zlib.h"
static const char *TAG = "WEATHER";


// 定义安全释放宏
#define SAFE_FREE(ptr) do { if (ptr) { free(ptr); ptr = NULL; } } while(0)

// 内部使用的缓冲区
static char weather_buffer[8196];
static size_t weather_len = 0;

// 用于存储 Content-Encoding 头部值
static char content_encoding_value[32] = {0};

// URL编码函数
static void url_encode(char *dest, const char *src, size_t max_len) {
    size_t i = 0, j = 0;
    while (src[i] != '\0' && j < max_len - 1) {
        unsigned char c = (unsigned char)src[i];
        if (isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') {
            dest[j++] = src[i++];
        } else {
            if (j + 3 >= max_len) break;  // 额外的安全检查
            snprintf(&dest[j], max_len - j, "%%%02X", c);
            j += 3;
            i++;
        }
    }
    dest[j] = '\0';
}

// HTTP事件处理器
static esp_err_t weather_http_handler(esp_http_client_event_t *evt) {
    switch(evt->event_id) {
        case HTTP_EVENT_ON_HEADER:
            // ESP_LOGI(TAG, "HTTP_EVENT_ON_HEADER, key=%s, value=%s", evt->header_key, evt->header_value);
            // 存储Content-Encoding头
            if (strcasecmp(evt->header_key, "Content-Encoding") == 0) {
                strlcpy(content_encoding_value, evt->header_value, sizeof(content_encoding_value));
            }
            break;

        case HTTP_EVENT_ON_DATA:
            if (weather_len + evt->data_len >= sizeof(weather_buffer)) {
                ESP_LOGE(TAG, "Buffer overflow");
                return ESP_FAIL;
            }
            memcpy(weather_buffer + weather_len, evt->data, evt->data_len);
            weather_len += evt->data_len;
            break;
        default:
            break;
    }
    return ESP_OK;
}

// 解压 gzip 数据
static char* decompress_gzip_data(const char *compressed_data, int compressed_len) {
    z_stream strm;
    strm.zalloc = Z_NULL;
    strm.zfree = Z_NULL;
    strm.opaque = Z_NULL;
    strm.avail_in = compressed_len;
    strm.next_in = (Bytef *)compressed_data;

    // 分配一个足够大的缓冲区来存储解压后的数据
    char *uncompressed_data = malloc(compressed_len * 2); // 假设解压后数据不会超过两倍
    if (uncompressed_data == NULL) {
        ESP_LOGE(TAG, "Failed to allocate memory for uncompressed data");
        return NULL;
    }

    strm.avail_out = compressed_len * 2;
    strm.next_out = (Bytef *)uncompressed_data;

    int ret = inflateInit2(&strm, 16 + MAX_WBITS);
    if (ret != Z_OK) {
        ESP_LOGE(TAG, "inflateInit2 failed: %d", ret);
        free(uncompressed_data);
        return NULL;
    }

    ret = inflate(&strm, Z_NO_FLUSH);
    if (ret != Z_STREAM_END) {
        ESP_LOGE(TAG, "inflate failed: %d", ret);
        inflateEnd(&strm);
        free(uncompressed_data);
        return NULL;
    }

    inflateEnd(&strm);

    // 确保解压后的数据以 null 结尾
    uncompressed_data[strm.total_out] = '\0';

    return uncompressed_data;
}

// 执行HTTP请求
static char* weather_http_request(const char *url) {
    esp_http_client_config_t config = {
        .url = url,
        .method = HTTP_METHOD_GET,
        .event_handler = weather_http_handler,
        .timeout_ms = 60000,
        .buffer_size = 3072,
        .crt_bundle_attach = esp_crt_bundle_attach,
    };

    esp_http_client_handle_t client = esp_http_client_init(&config);

    weather_len = 0;
    memset(weather_buffer, 0, sizeof(weather_buffer));
    memset(content_encoding_value, 0, sizeof(content_encoding_value));

    esp_err_t err = esp_http_client_perform(client);    // 执行HTTP请求
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Request failed: %s", esp_err_to_name(err));
        esp_http_client_cleanup(client);
        return NULL;
    }

    if (weather_len >= sizeof(weather_buffer)) {
        weather_len = sizeof(weather_buffer) - 1;
    }
    weather_buffer[weather_len] = '\0';

    // 检查是否是 gzip 压缩数据
    if (content_encoding_value[0] && strcmp(content_encoding_value, "gzip") == 0) {
        ESP_LOGI(TAG, "Data is gzip compressed, decompressing...");
        char *uncompressed_data = decompress_gzip_data(weather_buffer, weather_len);
        if (uncompressed_data) {
            esp_http_client_cleanup(client);
            return uncompressed_data;
        } else {
            esp_http_client_cleanup(client);
            return NULL;
        }
    }

    esp_http_client_cleanup(client);
    return strdup(weather_buffer);
}

location_info_t* get_city_by_ip(const char *ip) {
    char url[128];
    // 使用ip-api.com的API
    snprintf(url, sizeof(url), "http://ip-api.com/json/%s?lang=zh-CN", ip ? ip : "");

    char *response = weather_http_request(url);
    if (!response) return NULL;

    cJSON *root = cJSON_Parse(response);
    if (!root) {
        free(response);
        return NULL;
    }

    location_info_t *loc_info = calloc(1, sizeof(location_info_t));
    if (!loc_info) {
        cJSON_Delete(root);
        free(response);
        return NULL;
    }

    // 解析IP信息
    cJSON *status = cJSON_GetObjectItem(root, "status");
    if (status && cJSON_IsString(status) && strcmp(status->valuestring, "success") == 0) {
        // 解析省份和城市信息
        cJSON *regionName = cJSON_GetObjectItem(root, "regionName");
        cJSON *city = cJSON_GetObjectItem(root, "city");
        cJSON *isp = cJSON_GetObjectItem(root, "isp");
        cJSON *query = cJSON_GetObjectItem(root, "query");

        if (regionName && cJSON_IsString(regionName))
            loc_info->province = strdup(regionName->valuestring);
        if (city && cJSON_IsString(city))
            loc_info->city = strdup(city->valuestring);
        if (isp && cJSON_IsString(isp))
            loc_info->isp = strdup(isp->valuestring);
        if (query && cJSON_IsString(query))
            loc_info->ip_address = strdup(query->valuestring);
    }

    cJSON_Delete(root);
    free(response);
    return loc_info;
}

// 获取和风天气的城市ID
static char* get_hefeng_location_id(const char *city_name, const char *api_host, const char *api_key) {
    char url[256];
    char encoded_city[64] = {0};
    url_encode(encoded_city, city_name, sizeof(encoded_city));

    snprintf(url, sizeof(url), "https://%s/geo/v2/city/lookup?key=%s&location=%s&number=1",
            api_host, api_key, encoded_city);

    char *response = weather_http_request(url);
    if (!response) return NULL;

    cJSON *root = cJSON_Parse(response);
    if (!root) {
        free(response);
        return NULL;
    }
    char *location_id = NULL;
    cJSON *code = cJSON_GetObjectItem(root, "code");
    if (code && cJSON_IsString(code) && strcmp(code->valuestring, "200") == 0) {
        cJSON *location = cJSON_GetObjectItem(root, "location");
        if (location && cJSON_IsArray(location)) {
            cJSON *first_item = cJSON_GetArrayItem(location, 0);
            if (first_item) {
                cJSON *id = cJSON_GetObjectItem(first_item, "id");
                if (id && cJSON_IsString(id)) {
                    location_id = strdup(id->valuestring);
                }
            }
        }
    }
    cJSON_Delete(root);
    free(response);
    return location_id;
}

// 解析和风天气
static weather_info_t* parse_hefeng(const char *json) {
    cJSON *root = cJSON_Parse(json);
    if (!root) return NULL;

    weather_info_t *info = calloc(1, sizeof(weather_info_t));
    if (!info) {
        cJSON_Delete(root);
        return NULL;
    }

    cJSON *now = cJSON_GetObjectItem(root, "now");
    if (now) {
        // 基本天气信息
        info->weather = strdup(cJSON_GetObjectItem(now, "text")->valuestring);
        info->temperature = atof(cJSON_GetObjectItem(now, "temp")->valuestring);
        info->feels_like = atof(cJSON_GetObjectItem(now, "feelsLike")->valuestring);
        info->humidity = atof(cJSON_GetObjectItem(now, "humidity")->valuestring);

        // 风信息
        info->wind_dir = strdup(cJSON_GetObjectItem(now, "windDir")->valuestring);
        info->wind_scale = strdup(cJSON_GetObjectItem(now, "windScale")->valuestring);
        info->wind_speed = atof(cJSON_GetObjectItem(now, "windSpeed")->valuestring);

        // 其他气象数据
        info->precip = atof(cJSON_GetObjectItem(now, "precip")->valuestring);
        info->pressure = atof(cJSON_GetObjectItem(now, "pressure")->valuestring);
        info->visibility = atof(cJSON_GetObjectItem(now, "vis")->valuestring);
        info->cloud = atof(cJSON_GetObjectItem(now, "cloud")->valuestring);
        info->dew_point = atof(cJSON_GetObjectItem(now, "dew")->valuestring);

        // 更新时间
        info->update_time = strdup(cJSON_GetObjectItem(root, "updateTime")->valuestring);
    }

    cJSON_Delete(root);
    return info;
}

weather_info_t* weather_get(weather_config_t *config) {

    location_info_t *location_info = NULL;
    // 如果配置中指定了位置，直接使用
    if (config->city && strlen(config->city) > 0) {
        location_info = calloc(1, sizeof(location_info_t));
        location_info->city = strdup(config->city);
    }
    // 否则自动获取位置
    else {
        // 通过IP获取城市信息
        location_info = get_city_by_ip(NULL);

        if (!location_info) {
            ESP_LOGE(TAG, "Failed to get city by IP");
            return NULL;
        }
        ESP_LOGI(TAG, "Location: %s %s", location_info->province, location_info->city);
    }

    char url[256];
    weather_info_t *weather_info = NULL;
    char encoded_city[64] = {0};
    char *response = NULL;
    switch(config->type) {
        case WEATHER_HEFENG:
            if (!config->api_host || !config->api_key) {
                ESP_LOGE(TAG, "HEFENG API host or key is not configured");
                return NULL;
            }
            char *location_id = get_hefeng_location_id(location_info->city, config->api_host, config->api_key);
            if (!location_id) {
                ESP_LOGE(TAG, "Failed to get location ID for city: %s", location_info->city);
                location_info_free(location_info);
                return NULL;
            }

            snprintf(url, sizeof(url), "https://%s/v7/weather/now?location=%s&key=%s",
                    config->api_host, location_id, config->api_key);
            response = weather_http_request(url);
            if (response) {
                weather_info = parse_hefeng(response);
                free(response);
            }

            free(location_id);
            break;

        default:
            break;
    }
    if(weather_info!=NULL) {
        weather_info->location_info = location_info; // 保存位置信息
    }
    return weather_info;
}

void weather_print_info(const weather_info_t *info) {
    if (!info) return;

    // 天气符号映射
    const char* weather_icon = "☁️";
    if (info->weather) {
        if (strstr(info->weather, "晴")) weather_icon = "☀️";
        else if (strstr(info->weather, "雨")) weather_icon = "🌧️";
        else if (strstr(info->weather, "雪")) weather_icon = "❄️";
        else if (strstr(info->weather, "雷")) weather_icon = "⛈️";
        else if (strstr(info->weather, "雾")) weather_icon = "🌫️";
        else if (strstr(info->weather, "风")) weather_icon = "🌬️";
    }

    printf("\n  🌈 WEATHER REPORT %s\n", weather_icon);
    printf("%s\n"," _ _ _ _____ _____ _____ _____ _____ _____ ");
    printf("%s\n","| | | |   __|  _  |_   _|  |  |   __| __  |");
    printf("%s\n","| | | |   __|     | | | |     |   __|    -|");
    printf("%s\n","|_____|_____|__|__| |_| |__|__|_____|__|__|\n");

    // 位置信息
    if (info->location_info) {
        char city[64] = {0};
        if (info->location_info->province && info->location_info->city) {
            snprintf(city, sizeof(city), "%s·%s",
                    info->location_info->province,
                    info->location_info->city);
        } else if (info->location_info->province) {
            snprintf(city, sizeof(city), "%s",
                    info->location_info->province);
        } else if (info->location_info->city) {
            snprintf(city, sizeof(city), "%s",
                    info->location_info->city);
        }
        printf("📍 位置: %s\n", city);
    }

    // 预格式化带单位的数据
    char temp_str[16] = "", feels_str[16] = "", humidity_str[16] = "";
    char precip_str[16] = "", pressure_str[16] = "", vis_str[16] = "";
    char cloud_str[16] = "", dew_str[16] = "", wspeed_str[16] = "";

    if (info->temperature != 0.0f) snprintf(temp_str, sizeof(temp_str), "%.1f℃", info->temperature);
    if (info->feels_like != 0.0f) snprintf(feels_str, sizeof(feels_str), "%.1f℃", info->feels_like);
    if (info->humidity != 0.0f) snprintf(humidity_str, sizeof(humidity_str), "%.1f%%", info->humidity);
    if (info->wind_speed != 0.0f) snprintf(wspeed_str, sizeof(wspeed_str), "%.1fkm/h", info->wind_speed);
    if (info->precip != 0.0f) snprintf(precip_str, sizeof(precip_str), "%.1fmm", info->precip);
    if (info->pressure != 0.0f) snprintf(pressure_str, sizeof(pressure_str), "%.1fhPa", info->pressure);
    if (info->visibility != 0.0f) snprintf(vis_str, sizeof(vis_str), "%.1fkm", info->visibility);
    if (info->cloud != 0.0f) snprintf(cloud_str, sizeof(cloud_str), "%.1f%%", info->cloud);
    if (info->dew_point != 0.0f) snprintf(dew_str, sizeof(dew_str), "%.1f℃", info->dew_point);

    printf("┌───────────────────────────────────────┐\n");
    bool is_empty =
        (!info->weather || strlen(info->weather) == 0) &&
        info->temperature == 0.0f &&
        info->feels_like == 0.0f &&
        info->humidity == 0.0f &&
        (!info->wind_dir || strlen(info->wind_dir) == 0) &&
        (!info->wind_scale || strlen(info->wind_scale) == 0) &&
        info->wind_speed == 0.0f &&
        info->precip == 0.0f &&
        info->pressure == 0.0f &&
        info->visibility == 0.0f &&
        info->cloud == 0.0f &&
        info->dew_point == 0.0f;

    if (is_empty)
    {
        printf("│ ⚠️ 未获取到有效的天气数据             │\n");
        goto end;
    }

    if (info->weather) printf("│ %s  天气: %-29s │\n", weather_icon, info->weather);
    if (info->temperature != 0.0f) printf("│ 🌡️  温度: %-30s │\n", temp_str);
    if (info->feels_like != 0.0f) printf("│ 🤒 体感: %-30s │\n", feels_str);
    if (info->humidity != 0.0f) printf("│ 💧 湿度: %-28s │\n", humidity_str);
    if (info->wind_dir) printf("│ 🍃 风向: %-31s │\n", info->wind_dir);
    if (info->wind_scale) printf("│ 💨 风力: %-28s │\n", info->wind_scale);
    if (info->wind_speed != 0.0f) printf("│ 🌬️  风速: %-28s │\n", wspeed_str);
    if (info->precip != 0.0f) printf("│ 🌧️  降水: %-28s │\n", precip_str);
    if (info->pressure != 0.0f) printf("│ ⏲️  气压: %-28s │\n", pressure_str);
    if (info->visibility != 0.0f) printf("│ 👁️  能见度: %-26s │\n", vis_str);
    if (info->cloud != 0.0f) printf("│ ☁️  云量: %-28s │\n", cloud_str);
    if (info->dew_point != 0.0f) printf("│ 💦 露点: %-30s │\n", dew_str);

end:
        printf("└───────────────────────────────────────┘\n");

    if (info->update_time) printf("\n🕒 更新时间: %s\n", info->update_time);
    printf("\n");
}

void location_info_free(location_info_t *location_info) {
    if (!location_info) return;

    SAFE_FREE(location_info->ip_address);
    SAFE_FREE(location_info->province);
    SAFE_FREE(location_info->city);
    SAFE_FREE(location_info->isp);
    SAFE_FREE(location_info);
}

void weather_info_free(weather_info_t *info) {
    if (!info) return;

    // 释放天气信息
    SAFE_FREE(info->weather);
    SAFE_FREE(info->wind_dir);
    SAFE_FREE(info->wind_scale);
    SAFE_FREE(info->update_time);

    // 释放位置信息
    if (info->location_info) {
        location_info_free(info->location_info);
    }
    SAFE_FREE(info);
}


//转存收集到的天气信息到存储结构体中方便调用并节省数据
void weather_InfoStorage(const weather_info_t *InfoSource, weather_storage_t *Storage) {  
    if (!InfoSource || !Storage) return;

    Storage->temp       = InfoSource->temperature;  //将原结构体中的数据搬运到存储结构体中
    Storage->feels_like = InfoSource->feels_like;
    Storage->humidity   = InfoSource->humidity;
    Storage->wind_speed = InfoSource->wind_speed;
    Storage->pressure   = InfoSource->pressure;
    Storage->precip     = InfoSource->precip;

    //字符串拷贝到静态数组
    if (InfoSource->weather) {
        strlcpy(Storage->text, InfoSource->weather, sizeof(Storage->text));
    } else {
        Storage->text[0] = '\0';
    }

    if (InfoSource->location_info && InfoSource->location_info->city) {
        strlcpy(Storage->city, InfoSource->location_info->city, sizeof(Storage->city));
    } else {
        Storage->city[0] = '\0';
    }

    Storage->is_valid = true;
}




// HTTP 响应字节收集上下文
typedef struct {
    uint8_t *raw_buf;
    size_t raw_len;
    size_t capacity;
} http_raw_ctx_t;

// cJSON 安全提取字符串辅助函数（自动 strdup，解析失败返回 NULL）
static inline char* json_get_string(cJSON *parent, const char *key) {
    cJSON *item = cJSON_GetObjectItem(parent, key);
    return (item && cJSON_IsString(item) && item->valuestring) ? strdup(item->valuestring) : NULL;
}

// 释放预警动态结构体
void weather_alert_free(weather_alert_info_t *alert_info) {
    if (!alert_info) return;

    if (alert_info->items) {
        for (int i = 0; i < alert_info->count; i++) {
            SAFE_FREE(alert_info->items[i].id);
            SAFE_FREE(alert_info->items[i].sender_name);
            SAFE_FREE(alert_info->items[i].headline);
            SAFE_FREE(alert_info->items[i].severity);
            SAFE_FREE(alert_info->items[i].color_code);
            SAFE_FREE(alert_info->items[i].pub_time);
            SAFE_FREE(alert_info->items[i].event_type.name);
            SAFE_FREE(alert_info->items[i].event_type.code);
        }
        free(alert_info->items);
    }
    if (alert_info->location_info) {
        location_info_free(alert_info->location_info);
    }
    free(alert_info);
}

// 内部函数：通过 IP-API 自动获取设备经纬度和位置
static location_info_t* get_current_location_with_coords(double *out_lat, double *out_lon) {
    char *response = weather_http_request("http://ip-api.com/json/?lang=zh-CN");
    if (!response) return NULL;

    cJSON *root = cJSON_Parse(response);
    free(response);
    if (!root) return NULL;

    location_info_t *loc_info = NULL;
    cJSON *status = cJSON_GetObjectItem(root, "status");

    if (status && cJSON_IsString(status) && strcmp(status->valuestring, "success") == 0) {
        loc_info = calloc(1, sizeof(location_info_t));
        if (loc_info) {
            loc_info->province   = json_get_string(root, "regionName");
            loc_info->city       = json_get_string(root, "city");
            loc_info->isp        = json_get_string(root, "isp");
            loc_info->ip_address = json_get_string(root, "query");
        }

        cJSON *lat = cJSON_GetObjectItem(root, "lat");
        cJSON *lon = cJSON_GetObjectItem(root, "lon");
        if (out_lat && lat && cJSON_IsNumber(lat)) *out_lat = lat->valuedouble;
        if (out_lon && lon && cJSON_IsNumber(lon)) *out_lon = lon->valuedouble;
    }

    cJSON_Delete(root);
    return loc_info;
}

// 内部函数：解析最新天气预警 API 返回的 JSON (去除 description/instruction 以节省内存)
static weather_alert_info_t* parse_hefeng_alert_v1(const char *json) {
    if (!json) return NULL;

    cJSON *root = cJSON_Parse(json);
    if (!root) {
        ESP_LOGE(TAG, "JSON Parse Error!");
        return NULL;
    }

    cJSON *metadata = cJSON_GetObjectItem(root, "metadata");
    if (metadata) {
        cJSON *zeroResult = cJSON_GetObjectItem(metadata, "zeroResult");
        if (zeroResult && cJSON_IsTrue(zeroResult)) {
            ESP_LOGI(TAG, "当前坐标无生效预警 (zeroResult: true)");
            cJSON_Delete(root);
            return NULL;
        }
    }

    cJSON *alerts = cJSON_GetObjectItem(root, "alerts");
    if (!alerts || !cJSON_IsArray(alerts)) {
        cJSON_Delete(root);
        return NULL;
    }

    int alert_count = cJSON_GetArraySize(alerts);
    if (alert_count == 0) {
        cJSON_Delete(root);
        return NULL;
    }

    weather_alert_info_t *alert_info = calloc(1, sizeof(weather_alert_info_t));
    if (!alert_info) {
        cJSON_Delete(root);
        return NULL;
    }

    alert_info->count = alert_count;
    alert_info->items = calloc(alert_count, sizeof(weather_alert_item_t));

    for (int i = 0; i < alert_count; i++) {
        cJSON *item = cJSON_GetArrayItem(alerts, i);
        if (!item) continue;

        // 仅解析与存储基础核心信息
        alert_info->items[i].id          = json_get_string(item, "id");
        alert_info->items[i].sender_name = json_get_string(item, "senderName");
        alert_info->items[i].headline    = json_get_string(item, "headline");
        alert_info->items[i].severity    = json_get_string(item, "severity");
        alert_info->items[i].pub_time    = json_get_string(item, "issuedTime");

        // 解析事件类型 (eventType.name / eventType.code)
        cJSON *eventType = cJSON_GetObjectItem(item, "eventType");
        if (eventType) {
            alert_info->items[i].event_type.name = json_get_string(eventType, "name");
            alert_info->items[i].event_type.code = json_get_string(eventType, "code");
        }

        // 解析颜色代码 (color.code)
        cJSON *color = cJSON_GetObjectItem(item, "color");
        if (color) {
            alert_info->items[i].color_code = json_get_string(color, "code");
        }
    }

    cJSON_Delete(root);
    return alert_info;
}

static esp_err_t http_event_handler(esp_http_client_event_t *evt) {
    http_raw_ctx_t *ctx = (http_raw_ctx_t *)evt->user_data;
    if (evt->event_id == HTTP_EVENT_ON_DATA && ctx && ctx->raw_buf) {
        if (ctx->raw_len + evt->data_len < ctx->capacity) {
            memcpy(ctx->raw_buf + ctx->raw_len, evt->data, evt->data_len);
            ctx->raw_len += evt->data_len;
        }
    }
    return ESP_OK;
}

// 通用 Gzip 解压函数
static char* decompress_gzip(const uint8_t *src, size_t src_len) {
    if (!src || src_len < 18 || src[0] != 0x1f || src[1] != 0x8b) {
        return NULL;
    }

    size_t dest_len = 8192;
    char *dest = calloc(1, dest_len);
    if (!dest) return NULL;

    z_stream strm = {
        .next_in   = (Bytef *)src,
        .avail_in  = src_len,
        .next_out  = (Bytef *)dest,
        .avail_out = dest_len - 1
    };

    if (inflateInit2(&strm, 47) != Z_OK) {
        free(dest);
        return NULL;
    }

    int ret = inflate(&strm, Z_FINISH);
    inflateEnd(&strm);

    if (ret != Z_STREAM_END && ret != Z_OK) {
        free(dest);
        return NULL;
    }

    dest[strm.total_out] = '\0';
    return dest;
}

// 自动通过 IP 定位并获取最新的天气预警信息
weather_alert_info_t* weather_get_alert(weather_config_t *config) {
    if (!config || !config->api_host || !config->api_key) {
        ESP_LOGE(TAG, "API host or key is not configured");
        return NULL;
    }

    double lat = 0.0, lon = 0.0;
    location_info_t *loc_info = get_current_location_with_coords(&lat, &lon);
    if (!loc_info) {
        ESP_LOGE(TAG, "Failed to get location by IP");
        return NULL;
    }
    char url[256];
    snprintf(url, sizeof(url), "https://%s/weatheralert/v1/current/%.2f/%.2f?key=%s", 
             config->api_host, lat, lon, config->api_key);

    http_raw_ctx_t raw_ctx = {
        .raw_buf  = calloc(1, 4096),
        .capacity = 4096,
        .raw_len  = 0
    };

    if (!raw_ctx.raw_buf) {
        location_info_free(loc_info);
        return NULL;
    }

    esp_http_client_config_t http_config = {
        .url               = url,
        .event_handler     = http_event_handler,
        .user_data         = &raw_ctx,
        .crt_bundle_attach = esp_crt_bundle_attach,
        .timeout_ms        = 10000,
        .buffer_size       = 2048,
        .buffer_size_tx    = 1024,
    };

    esp_http_client_handle_t client = esp_http_client_init(&http_config);
    if (!client) {
        free(raw_ctx.raw_buf);
        location_info_free(loc_info);
        return NULL;
    }

    esp_err_t err = esp_http_client_perform(client);
    char *json_string = NULL;

    if (err == ESP_OK && esp_http_client_get_status_code(client) == 200) {
        if (raw_ctx.raw_len > 2 && raw_ctx.raw_buf[0] == 0x1f && raw_ctx.raw_buf[1] == 0x8b) {
            json_string = decompress_gzip(raw_ctx.raw_buf, raw_ctx.raw_len);
        } else {
            json_string = strndup((char *)raw_ctx.raw_buf, raw_ctx.raw_len);
        }
    }

    esp_http_client_cleanup(client);
    free(raw_ctx.raw_buf);

    if (!json_string) {
        location_info_free(loc_info);
        return NULL;
    }

    weather_alert_info_t *alert_info = parse_hefeng_alert_v1(json_string);
    free(json_string);

    if (alert_info) {
        alert_info->location_info = loc_info;
    } else {
        location_info_free(loc_info);
    }

    return alert_info;
}

// 终端打印预警信息函数
void weather_print_alert_info(const weather_alert_info_t *alert_info) {
    if (!alert_info) return;

    printf("\n 🚨 WEATHER ALERT REPORT 🚨\n");
    printf("========================================\n");

    if (alert_info->location_info) {
        printf("📍 位置: %s\n", alert_info->location_info->city ? alert_info->location_info->city : "未知");
    }

    if (alert_info->count == 0 || !alert_info->items) {
        printf("│ ✅ 当前地区无生效中的官方预警 │\n\n");
        return;
    }

    printf("⚠️ 当前区域生效预警数量: %d 条\n", alert_info->count);

    for (int i = 0; i < alert_info->count; i++) {
        weather_alert_item_t *item = &alert_info->items[i];
        const char *color_icon = "⚪";
        if (item->color_code) {
            if (strcasecmp(item->color_code, "blue") == 0) color_icon = "🔵";
            else if (strcasecmp(item->color_code, "yellow") == 0) color_icon = "🟡";
            else if (strcasecmp(item->color_code, "orange") == 0) color_icon = "🟠";
            else if (strcasecmp(item->color_code, "red") == 0) color_icon = "🔴";
        }

        printf("\n┌─ [预警项 #%d] %s %s ─────────────────┐\n", 
               i + 1, color_icon, item->event_type.name ? item->event_type.name : "预警");
        
        if (item->headline)    printf("│ 📢 标题: %s\n", item->headline);
        if (item->sender_name) printf("│ 🏛️ 发布: %s\n", item->sender_name);
        if (item->pub_time)    printf("│ 🕒 时间: %s\n", item->pub_time);
        if (item->severity)    printf("│ 📊 级别: %s (颜色: %s)\n", item->severity, item->color_code ? item->color_code : "N/A");
        printf("└───────────────────────────────────────┘\n");
    }
    printf("\n");
}

// 精简转存函数（存储基础信息）
void weather_AlertStorage(const weather_alert_info_t *InfoSource, weather_alert_storage_t *Storage) {
    if (!Storage) return;

    memset(Storage, 0, sizeof(weather_alert_storage_t));

    if (!InfoSource || InfoSource->count == 0 || !InfoSource->items) {
        Storage->is_valid = false;
        return;
    }

    if (InfoSource->location_info && InfoSource->location_info->city) {
        strlcpy(Storage->city, InfoSource->location_info->city, sizeof(Storage->city));
    }

    uint8_t copy_count = InfoSource->count > MAX_ALERT_STORAGE_COUNT ? MAX_ALERT_STORAGE_COUNT : InfoSource->count;
    Storage->count = copy_count;

    for (uint8_t i = 0; i < copy_count; i++) {
        const weather_alert_item_t *src_item = &InfoSource->items[i];
        weather_alert_item_storage_t *dest_item = &Storage->items[i];

        if (src_item->id)              strlcpy(dest_item->id, src_item->id, sizeof(dest_item->id));
        if (src_item->headline)        strlcpy(dest_item->headline, src_item->headline, sizeof(dest_item->headline));
        if (src_item->event_type.name) strlcpy(dest_item->event_name, src_item->event_type.name, sizeof(dest_item->event_name));
        if (src_item->severity)        strlcpy(dest_item->severity, src_item->severity, sizeof(dest_item->severity));
        if (src_item->color_code)      strlcpy(dest_item->color_code, src_item->color_code, sizeof(dest_item->color_code));
        if (src_item->pub_time)        strlcpy(dest_item->pub_time, src_item->pub_time, sizeof(dest_item->pub_time));
    }

    Storage->is_valid = true;
}




