#define SUPABASE_HOST L"ajqcinbqcrsgcxfgsmds.supabase.co"
#define SUPABASE_KEY  L"sb_publishable_N0LqoWzed-JPuEcpBgiEUw_xVgur3vI"
#define _WIN32_IE 0x0600
#define _WIN32_WINNT 0x0600
#define _CRT_SECURE_NO_WARNINGS
#include <winsock2.h>
#include <windows.h>
#include <shellapi.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#pragma comment(lib, "ws2_32.lib")
#pragma comment(lib, "shell32.lib")

#define PORT 8080
#define CHECK_INTERVAL_MS (30 * 60 * 1000)

typedef struct {
    char bill_code[64];
    char bill_name[128];
    double amount;
    char due_date[32];
    int days_left;
} Bill;

int calculate_days_left(const char *due_str) {
    int y, m, d;
    if (sscanf(due_str, "%d-%d-%d", &y, &m, &d) != 3) return 999;

    time_t now = time(NULL);
    struct tm today_tm = *localtime(&now);
    today_tm.tm_hour = 0;
    today_tm.tm_min = 0;
    today_tm.tm_sec = 0;
    time_t today_epoch = mktime(&today_tm);

    struct tm due_tm = {0};
    due_tm.tm_year = y - 1900;
    due_tm.tm_mon = m - 1;
    due_tm.tm_mday = d;
    due_tm.tm_hour = 0;
    due_tm.tm_min = 0;
    due_tm.tm_sec = 0;
    time_t due_epoch = mktime(&due_tm);

    double diff_sec = difftime(due_epoch, today_epoch);
    return (int)(diff_sec / 86400.0 + (diff_sec >= 0 ? 0.5 : -0.5));
}

// Replace lines 50-65 (show_windows_notification) with this:
void show_windows_notification(const char *title, const char *message, int is_red) {
    char cmd[1024];
    const char *icon = is_red ? "Error" : "Warning";
    snprintf(cmd, sizeof(cmd),
             "powershell -NoProfile -WindowStyle Hidden -Command \""
             "Add-Type -AssemblyName System.Windows.Forms; "
             "$n = New-Object System.Windows.Forms.NotifyIcon; "
             "$n.Icon = [System.Drawing.SystemIcons]::%s; "
             "$n.BalloonTipIcon = '%s'; "
             "$n.BalloonTipTitle = '%s'; "
             "$n.BalloonTipText = '%s'; "
             "$n.Visible = $true; "
             "$n.ShowBalloonTip(5000); "
             "Start-Sleep -Seconds 6; "
             "$n.Dispose()\"",
             icon, icon, title, message);
    system(cmd);
}

void check_supabase_and_notify(void) {
    char host[256] = {0};
    char key[512] = {0};
    wcstombs(host, SUPABASE_HOST, sizeof(host) - 1);
    wcstombs(key, SUPABASE_KEY, sizeof(key) - 1);

    char cmd[2048];
    snprintf(cmd, sizeof(cmd),
             "curl -s \"https://%s/rest/v1/bills?select=bill_code,bill_name,amount,due_date\" -H \"apikey: %s\"",
             host, key);

    FILE *pipe = _popen(cmd, "r");
    if (!pipe) return;

    char json[32768] = {0};
    size_t total = 0, n = 0;
    while ((n = fread(json + total, 1, sizeof(json) - total - 1, pipe)) > 0) {
        total += n;
    }
    json[total] = '\0';
    _pclose(pipe);

    char *cursor = json;
    while ((cursor = strstr(cursor, "\"bill_code\"")) != NULL) {
        Bill b = {0};
        char *p_code = strstr(cursor, "\"bill_code\":\"");
        char *p_name = strstr(cursor, "\"bill_name\":\"");
        char *p_amt  = strstr(cursor, "\"amount\":");
        char *p_date = strstr(cursor, "\"due_date\":\"");

        if (p_code && p_name && p_amt && p_date) {
            sscanf(p_code + 13, "%63[^\"]", b.bill_code);
            sscanf(p_name + 13, "%127[^\"]", b.bill_name);
            b.amount = atof(p_amt + 9);
            sscanf(p_date + 12, "%31[^\"]", b.due_date);

            b.days_left = calculate_days_left(b.due_date);

            if (b.days_left == 0) {
                char msg[256];
                snprintf(msg, sizeof(msg), "RED ALERT: %s (%s) of Rs. %.2f is DUE TODAY!",
                         b.bill_name, b.bill_code, b.amount);
                printf("[ALERT] %s\n", msg);
                show_windows_notification("Autopay: DUE TODAY (Red Alert)", msg, 1);
            } else if (b.days_left >= 1 && b.days_left <= 5) {
                char msg[256];
                snprintf(msg, sizeof(msg), "YELLOW ALERT: %s (%s) of Rs. %.2f due in %d day(s).",
                         b.bill_name, b.bill_code, b.amount, b.days_left);
                printf("[ALERT] %s\n", msg);
                show_windows_notification("Autopay: DUE SOON (Yellow Alert)", msg, 0);
            }
        }
        cursor += 11;
    }
}

DWORD WINAPI alert_worker_thread(LPVOID lpParam) {
    Sleep(4000);
    while (1) {
        printf("[Worker] Checking Supabase for Red/Yellow bill alerts...\n");
        check_supabase_and_notify();
        Sleep(CHECK_INTERVAL_MS);
    }
    return 0;
}

void send_file(SOCKET client, const char *filename, const char *content_type) {
    FILE *f = fopen(filename, "rb");
    if (!f) {
        const char *not_found = "HTTP/1.1 404 Not Found\r\nContent-Length: 9\r\n\r\nNot Found";
        send(client, not_found, (int)strlen(not_found), 0);
        return;
    }
    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    fseek(f, 0, SEEK_SET);

    char *body = (char *)malloc(size);
    fread(body, 1, size, f);
    fclose(f);

    char header[512];
    int hlen = snprintf(header, sizeof(header),
                        "HTTP/1.1 200 OK\r\nContent-Type: %s\r\nContent-Length: %ld\r\nAccess-Control-Allow-Origin: *\r\n\r\n",
                        content_type, size);
    send(client, header, hlen, 0);
    send(client, body, size, 0);
    free(body);
}

int main(void) {
    WSADATA wsa;
    WSAStartup(MAKEWORD(2, 2), &wsa);

    CreateThread(NULL, 0, alert_worker_thread, NULL, 0, NULL);

    SOCKET server_fd = socket(AF_INET, SOCK_STREAM, 0);
    struct sockaddr_in addr = {0};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = INADDR_ANY;
    addr.sin_port = htons(PORT);

    bind(server_fd, (struct sockaddr *)&addr, sizeof(addr));
    listen(server_fd, 10);

    printf("===================================================\n");
    printf(" Autopay Reminder C Server running on port %d\n", PORT);
    printf(" Open http://localhost:%d in your browser\n", PORT);
    printf("===================================================\n");

    while (1) {
        SOCKET client = accept(server_fd, NULL, NULL);
        if (client == INVALID_SOCKET) continue;

        char req[2048] = {0};
        recv(client, req, sizeof(req) - 1, 0);

        if (strncmp(req, "GET /style.css", 14) == 0) {
            send_file(client, "style.css", "text/css");
        } else if (strncmp(req, "GET /app.js", 11) == 0) {
            send_file(client, "app.js", "application/javascript");
        } else if (strncmp(req, "GET /sw.js", 10) == 0) {
            send_file(client, "sw.js", "application/javascript");
        } else if (strncmp(req, "GET /api/recheck", 16) == 0) {
            const char *ok = "HTTP/1.1 200 OK\r\nAccess-Control-Allow-Origin: *\r\nContent-Length: 2\r\n\r\nOK";
            send(client, ok, (int)strlen(ok), 0);
            check_supabase_and_notify();
        } else {
            send_file(client, "index.html", "text/html");
        }

       /* if (strncmp(req, "GET /style.css", 14) == 0) {
            send_file(client, "style.css", "text/css");
        } else if (strncmp(req, "GET /app.js", 11) == 0) {
            send_file(client, "app.js", "application/javascript");
        } else if (strncmp(req, "GET /api/recheck", 16) == 0) {
            const char *ok = "HTTP/1.1 200 OK\r\nAccess-Control-Allow-Origin: *\r\nContent-Length: 2\r\n\r\nOK";
            send(client, ok, (int)strlen(ok), 0);
            check_supabase_and_notify();
        } else {
            send_file(client, "index.html", "text/html");
        }*/

        closesocket(client);
    }

    WSACleanup();
    return 0;
}