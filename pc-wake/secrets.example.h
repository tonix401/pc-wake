// Copy to secrets.h and fill in. secrets.h is gitignored.
#define WIFI_SSID   "your-ssid"
#define WIFI_PASS   "your-wifi-password"
// Shared HMAC key, e.g. `openssl rand -hex 32`. The same string goes on the client.
#define WAKE_SECRET "replace-with-64-hex-chars"
// Optional fixed address: pick one outside the router's DHCP pool. Without these four lines the board uses DHCP.
// #define STATIC_IP 192, 168, 1, 250
// #define GATEWAY   192, 168, 1, 1
// #define SUBNET    255, 255, 255, 0
// #define DNS_IP    192, 168, 1, 1
