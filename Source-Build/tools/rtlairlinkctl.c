// SPDX-License-Identifier: GPL-2.0
/* RTLAirLink integration and release changes dated 2026-11-21. */
/*
 * rtlairlinkctl: talk to a loaded RTLAirLink kext.
 *
 *   sudo rtlairlinkctl up        start the radio (power on, firmware, calibration)
 *   sudo rtlairlinkctl scan      start the radio if needed, scan, print the networks
 *   sudo rtlairlinkctl join SSID join a network from the last scan; asks for the
 *                           password (just press Return for an open network)
 *   sudo rtlairlinkctl leave     leave the network
 *   sudo rtlairlinkctl down      stop the radio
 *        rtlairlinkctl status    print what the kext has published
 *   sudo rtlairlinkctl flush on|off   pass on received frames whose status report
 *                           from the chip is missing after 1 ms (default on)
 *   sudo rtlairlinkctl ax on|off use 802.11ax where the network offers it (default
 *                           on); takes effect at the next join
 *   sudo rtlairlinkctl rejoin on|off  join the network again when the connection
 *                           is lost (default on)
 *   sudo rtlairlinkctl probe     test: check that the access point still answers,
 *                           as the driver does when beacons go missing
 *   sudo rtlairlinkctl drop      test: drop the connection as if it had been lost
 *
 * Once a network is joined, traffic flows through the Ethernet-style
 * interface the kext publishes (the "interface" line of status, e.g. en7):
 * macOS configures it with DHCP like any other Ethernet port.
 *
 * Commands go in through IORegistryEntrySetCFProperties (the kext requires an
 * administrator); results come back as registry properties.
 */
#include <CoreFoundation/CoreFoundation.h>
#include <IOKit/IOKitLib.h>
#include <net/ethernet.h>
#include <net/if.h>
#include <spawn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <unistd.h>

extern char **environ;

static io_service_t find_service(void)
{
    return IOServiceGetMatchingService(kIOMainPortDefault, IOServiceMatching("RTLAirLink"));
}

/* @ssid, @passphrase: sent along as raw bytes when not NULL (for "join"). */
static kern_return_t send_request(io_service_t service, const char *command,
                                       const char *ssid, const char *passphrase,
                                       const uint8_t *trace_peer)
{
    CFStringRef value = CFStringCreateWithCString(NULL, command, kCFStringEncodingUTF8);
    CFMutableDictionaryRef dict = CFDictionaryCreateMutable(NULL, 2,
                                                            &kCFTypeDictionaryKeyCallBacks,
                                                            &kCFTypeDictionaryValueCallBacks);
    kern_return_t kr;

    CFDictionarySetValue(dict, CFSTR("RTW89Command"), value);
    if (ssid) {
        CFDataRef data = CFDataCreate(NULL, (const UInt8 *)ssid, (CFIndex)strlen(ssid));

        CFDictionarySetValue(dict, CFSTR("RTW89SSID"), data);
        CFRelease(data);
    }
    if (passphrase && passphrase[0]) {
        CFDataRef data = CFDataCreate(NULL, (const UInt8 *)passphrase, (CFIndex)strlen(passphrase));

        CFDictionarySetValue(dict, CFSTR("RTW89Passphrase"), data);
        CFRelease(data);
    }
    if (trace_peer) {
        CFDataRef data = CFDataCreate(NULL, trace_peer, ETHER_ADDR_LEN);
        CFDictionarySetValue(dict, CFSTR("RTW89AWDLPeer"), data);
        CFRelease(data);
    }
    kr = IORegistryEntrySetCFProperties(service, dict);

    CFRelease(dict);
    CFRelease(value);
    return kr;
}

static kern_return_t send_command(io_service_t service, const char *command)
{
    return send_request(service, command, NULL, NULL, NULL);
}

static kern_return_t send_u32_command(io_service_t service, const char *command,
                                      CFStringRef key, uint32_t num)
{
    CFStringRef value = CFStringCreateWithCString(NULL, command, kCFStringEncodingUTF8);
    CFNumberRef cfnum = CFNumberCreate(NULL, kCFNumberSInt32Type, &num);
    CFMutableDictionaryRef dict = CFDictionaryCreateMutable(NULL, 2,
                                                            &kCFTypeDictionaryKeyCallBacks,
                                                            &kCFTypeDictionaryValueCallBacks);
    kern_return_t kr;

    CFDictionarySetValue(dict, CFSTR("RTW89Command"), value);
    CFDictionarySetValue(dict, key, cfnum);
    kr = IORegistryEntrySetCFProperties(service, dict);
    CFRelease(dict);
    CFRelease(cfnum);
    CFRelease(value);
    return kr;
}

static long get_long(io_service_t service, CFStringRef key)
{
    CFTypeRef v = IORegistryEntryCreateCFProperty(service, key, NULL, 0);
    int value = 0;

    if (v && CFGetTypeID(v) == CFNumberGetTypeID())
        CFNumberGetValue(v, kCFNumberSInt32Type, &value);
    if (v)
        CFRelease(v);
    return value;
}

static int get_string(io_service_t service, CFStringRef key, char *buf, size_t len)
{
    CFTypeRef v = IORegistryEntryCreateCFProperty(service, key, NULL, 0);
    int ok = v && CFGetTypeID(v) == CFStringGetTypeID() &&
             CFStringGetCString(v, buf, (CFIndex)len, kCFStringEncodingUTF8);

    if (v)
        CFRelease(v);
    if (!ok)
        buf[0] = 0;
    return ok;
}

static void print_error(long error)
{
    if (!error)
        return;
    if (error == -2015 || error == -2002)
        printf("%-10s the AP gave up on the key handshake (802.11 reason %ld): "
               "usually a wrong password\n", "last error", -error - 2000);
    else if (error <= -2000)
        printf("%-10s the AP ended the connection, 802.11 reason %ld\n", "last error", -error - 2000);
    else if (error <= -1000)
        printf("%-10s the AP refused, 802.11 status %ld\n", "last error", -error - 1000);
    else if (error == -110)
        printf("%-10s timed out waiting for the AP\n", "last error");
    else
        printf("%-10s %ld\n", "last error", error);
}

/* The BSD name (en7, ...) of the kext's network interface, once it has one. */
static int get_interface(io_service_t service, char *name, size_t len)
{
    CFTypeRef v = IORegistryEntrySearchCFProperty(service, kIOServicePlane, CFSTR("BSD Name"),
                                                  NULL, kIORegistryIterateRecursively);
    int ok = v && CFGetTypeID(v) == CFStringGetTypeID() &&
             CFStringGetCString(v, name, (CFIndex)len, kCFStringEncodingUTF8);

    if (v)
        CFRelease(v);
    return ok;
}

static void print_interface(io_service_t service)
{
    char name[32];

    if (get_interface(service, name, sizeof(name)))
        printf("%-10s %s\n", "interface", name);
}

/* "0, 5" for the bits set in @tids. */
static const char *tid_list(long tids, char *buf, size_t len)
{
    size_t out = 0;
    int tid;

    buf[0] = 0;
    for (tid = 0; tid < 16 && out + 4 < len; tid++)
        if (tids & (1L << tid))
            out += (size_t)snprintf(buf + out, len - out, "%s%d", out ? ", " : "", tid);
    return out ? buf : "none";
}

static int run(const char *path, const char *a1, const char *a2, const char *a3)
{
    char *argv[] = { (char *)path, (char *)a1, (char *)a2, (char *)a3, NULL };
    int status = -1;
    pid_t pid;

    if (posix_spawn(&pid, path, NULL, NULL, argv, environ))
        return -1;
    waitpid(pid, &status, 0);
    return status;
}

/*
 * macOS only configures interfaces that belong to a network service, and it
 * does not create one for a port it has not seen before. If nothing has
 * brought the interface up, do what a service would: up, and DHCP. Once the
 * port has been added in System Settings this finds it up and leaves it alone.
 */
static void configure_interface(io_service_t service)
{
    struct ifreq ifr;
    char name[32];
    int fd, up = 1;

    if (geteuid() || !get_interface(service, name, sizeof(name)))
        return;

    memset(&ifr, 0, sizeof(ifr));
    strlcpy(ifr.ifr_name, name, sizeof(ifr.ifr_name));
    fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (fd >= 0) {
        if (!ioctl(fd, SIOCGIFFLAGS, &ifr))
            up = ifr.ifr_flags & IFF_UP;
        close(fd);
    }
    if (up)
        return;

    printf("%-10s bringing %s up with DHCP (no network service uses it)\n", "interface", name);
    run("/sbin/ifconfig", name, "up", NULL);
    run("/usr/sbin/ipconfig", "set", name, "DHCP");
}

static int get_bool(io_service_t service, CFStringRef key);

static void print_link(io_service_t service)
{
    char state[32], bssid[32];

    get_string(service, CFSTR("RTW89 Link State"), state, sizeof(state));
    get_string(service, CFSTR("RTW89 Link BSSID"), bssid, sizeof(bssid));
    if (!state[0])
        return;
    if (get_bool(service, CFSTR("RTW89 Rejoining")))
        printf("%-10s %s (connection lost; trying to join again, attempt %ld)\n", "link", state,
               get_long(service, CFSTR("RTW89 Rejoin Tries")) + 1);
    else
        printf("%-10s %s\n", "link", state);
    if (strcmp(state, "down")) {
        static const char *const modes[] = { "802.11a/b/g", "802.11n", "802.11ac", "802.11ax",
                                            "802.11be" };
        long mode = get_long(service, CFSTR("RTW89 Link Mode"));

        printf("%-10s %s, %ld MHz, AID %ld\n", "network", bssid,
               get_long(service, CFSTR("RTW89 Link Frequency")),
               get_long(service, CFSTR("RTW89 Link AID")));
        printf("%-10s %s, %ld MHz wide (centre %ld MHz), %ld stream(s)%s\n", "channel",
               mode >= 0 && mode <= 4 ? modes[mode] : "?",
               get_long(service, CFSTR("RTW89 Link Width")),
               get_long(service, CFSTR("RTW89 Link Center")),
               get_long(service, CFSTR("RTW89 Link Streams")),
               get_bool(service, CFSTR("RTW89 AX Allowed")) ? "" : " (802.11ax switched off)");
        printf("%-10s %ld EAPOL frame(s) from the AP\n", "handshake",
               get_long(service, CFSTR("RTW89 Link EAPOL Frames")));
    }
    print_interface(service);
    printf("%-10s sent %ld (dropped %ld), received %ld (dropped %ld: %ld not decrypted, "
           "%ld replayed, %ld duplicates)\n", "frames",
           get_long(service, CFSTR("RTW89 TX Frames")), get_long(service, CFSTR("RTW89 TX Dropped")),
           get_long(service, CFSTR("RTW89 RX Frames")), get_long(service, CFSTR("RTW89 RX Dropped")),
           get_long(service, CFSTR("RTW89 RX Undecrypted")),
           get_long(service, CFSTR("RTW89 RX Replayed")),
           get_long(service, CFSTR("RTW89 RX Duplicates")));
    printf("%-10s %ld frame(s) reached the driver more than 5 ms after the chip received them "
           "(worst %ld ms; %ld although the chip interrupted on arrival); %ld passed on "
           "without a status report (%s)\n", "timing",
           get_long(service, CFSTR("RTW89 RX Late")), get_long(service, CFSTR("RTW89 RX Late Max")),
           get_long(service, CFSTR("RTW89 RX Late With Interrupt")),
           get_long(service, CFSTR("RTW89 RX Status Flushed")),
           get_bool(service, CFSTR("RTW89 RX Status Flush")) ? "flush on" : "flush off");
    if (strcmp(state, "down")) {
        char tx[96], rx[96];

        printf("%-10s sending on TIDs: %s; receiving on TIDs: %s (%ld frame(s) released "
               "after waiting for a missing one)\n", "aggregation",
               tid_list(get_long(service, CFSTR("RTW89 TX Aggregation")), tx, sizeof(tx)),
               tid_list(get_long(service, CFSTR("RTW89 RX Aggregation")), rx, sizeof(rx)),
               get_long(service, CFSTR("RTW89 RX Reorder Timeouts")));
        get_string(service, CFSTR("RTW89 TX Rate"), tx, sizeof(tx));
        get_string(service, CFSTR("RTW89 RX Rate"), rx, sizeof(rx));
        if (tx[0] || rx[0])
            printf("%-10s sending at %s; last frame received at %s\n", "rates",
                   tx[0] ? tx : "?", rx[0] ? rx : "?");
        printf("%-10s %ld seen; reported missing %ld time(s), the access point then "
               "answered %ld; %ld changed the link's settings\n",
               "beacons", get_long(service, CFSTR("RTW89 Beacons")),
               get_long(service, CFSTR("RTW89 Beacon Losses")),
               get_long(service, CFSTR("RTW89 Probe Acks")),
               get_long(service, CFSTR("RTW89 Beacon Updates")));
    }
    printf("%-10s %ld while connected, %ld ms scanning in all; the "
           "latest took %ld ms over %ld channel(s)\n", "scans",
           get_long(service, CFSTR("RTW89 Scans Connected")),
           get_long(service, CFSTR("RTW89 Scan ms Connected")),
           get_long(service, CFSTR("RTW89 Last Scan ms")),
           get_long(service, CFSTR("RTW89 Last Scan Channels")));
    {
        char country[8];

        get_string(service, CFSTR("RTW89 Country"), country, sizeof(country));
        if (country[0])
            printf("%-10s tables of %s%s", "TX power", country,
                   !strcmp(country, "00") ? " (worldwide)" : "");
        if (country[0] && strcmp(state, "down"))
            printf("; limit here %.1f dBm on one antenna, %.1f on each of two",
                   (signed char)get_long(service, CFSTR("RTW89 TX Power Limit 1TX")) / 2.0,
                   (signed char)get_long(service, CFSTR("RTW89 TX Power Limit 2TX")) / 2.0);
        if (country[0])
            printf("\n");
    }
    printf("%-10s %s; the connection has come back %ld time(s)\n", "rejoin",
           get_bool(service, CFSTR("RTW89 Rejoin")) ? "on" : "off",
           get_long(service, CFSTR("RTW89 Rejoins")));
    print_error(get_long(service, CFSTR("RTW89 Link Error")));
}

static int get_bool(io_service_t service, CFStringRef key)
{
    CFTypeRef v = IORegistryEntryCreateCFProperty(service, key, NULL, 0);
    int result = v && CFGetTypeID(v) == CFBooleanGetTypeID() && CFBooleanGetValue(v);

    if (v)
        CFRelease(v);
    return result;
}

static void print_string(io_service_t service, CFStringRef key, const char *label)
{
    CFTypeRef v = IORegistryEntryCreateCFProperty(service, key, NULL, 0);
    char buf[128];

    if (v && CFGetTypeID(v) == CFStringGetTypeID() &&
        CFStringGetCString(v, buf, sizeof(buf), kCFStringEncodingUTF8))
        printf("%-10s %s\n", label, buf);
    if (v)
        CFRelease(v);
}

static long get_number(CFDictionaryRef dict, CFStringRef key)
{
    CFNumberRef n = CFDictionaryGetValue(dict, key);
    int v = 0;

    if (n && CFGetTypeID(n) == CFNumberGetTypeID())
        CFNumberGetValue(n, kCFNumberSInt32Type, &v);
    return v;
}

static void print_results(io_service_t service)
{
    CFArrayRef list = IORegistryEntryCreateCFProperty(service, CFSTR("RTW89 Scan Results"), NULL, 0);
    CFIndex i, n;

    if (!list || CFGetTypeID(list) != CFArrayGetTypeID()) {
        printf("no scan results\n");
        if (list)
            CFRelease(list);
        return;
    }

    n = CFArrayGetCount(list);
    printf("%ld network(s)\n", (long)n);
    if (n)
        printf("%-18s %4s %5s  %-10s %-10s %s\n", "BSSID", "CH", "RSSI", "MODE", "SECURITY", "SSID");
    for (i = 0; i < n; i++) {
        CFDictionaryRef bss = CFArrayGetValueAtIndex(list, i);
        CFStringRef bssid = CFDictionaryGetValue(bss, CFSTR("bssid"));
        CFDataRef ssid = CFDictionaryGetValue(bss, CFSTR("ssid"));
        char mac[32] = "?";
        char name[4 * 32 + 1];
        size_t out = 0;

        if (bssid)
            CFStringGetCString(bssid, mac, sizeof(mac), kCFStringEncodingUTF8);
        if (ssid && CFGetTypeID(ssid) == CFDataGetTypeID()) {
            const unsigned char *p = CFDataGetBytePtr(ssid);
            CFIndex len = CFDataGetLength(ssid), j;

            /* SSIDs are arbitrary bytes: show printable ASCII and UTF-8 as is,
             * escape control characters. */
            for (j = 0; j < len && out + 5 < sizeof(name); j++) {
                if (p[j] < 0x20 || p[j] == 0x7f)
                    out += snprintf(name + out, sizeof(name) - out, "\\x%02x", p[j]);
                else
                    name[out++] = (char)p[j];
            }
        }
        name[out] = 0;
        {
            static const char *const modes[] = { "a/b/g", "n", "ac", "ax", "be" };
            long mode = get_number(bss, CFSTR("mode")), sec = get_number(bss, CFSTR("security"));
            char how[24], security[24];

            snprintf(how, sizeof(how), "%s %ld", mode >= 0 && mode <= 4 ? modes[mode] : "?",
                     get_number(bss, CFSTR("width")));
            /* what this driver can join: open and WPA2-PSK without required PMF */
            snprintf(security, sizeof(security), "%s%s",
                     !sec ? "open" :
                     (sec & 0x02) && (sec & 0x04) ? "WPA2/3" :
                     sec & 0x02 ? "WPA2" :
                     sec & 0x04 ? "WPA3" :
                     sec & 0x08 ? "802.1X" : "WEP/WPA",
                     (sec & 0x10) || (sec && !(sec & 0x02)) ? " (no)" : "");
            /* rssi was stored as a 32-bit two's complement number */
            printf("%-18s %4ld %5d  %-10s %-10s %s\n", mac, get_number(bss, CFSTR("channel")),
                   (int)(signed char)get_number(bss, CFSTR("rssi")), how, security,
                   out ? name : "(hidden)");
        }
    }
    CFRelease(list);
}

int main(int argc, char **argv)
{
    const char *command = argc > 1 ? argv[1] : "status";
    io_service_t service = find_service();
    kern_return_t kr;
    int i;

    if (!service) {
        fprintf(stderr, "RTLAirLink is not loaded\n");
        return 1;
    }

    if (!strcmp(command, "status")) {
        print_string(service, CFSTR("RTW89 MAC Address"), "MAC");
        print_string(service, CFSTR("RTW89 Firmware Version"), "firmware");
        printf("%-10s %s\n", "radio", get_bool(service, CFSTR("RTW89 Radio Up")) ? "up" : "down");
        /* the counters are only refreshed on request */
        send_command(service, "results");
        print_link(service);
        print_results(service);
        return 0;
    }

    if (!strcmp(command, "log") || !strcmp(command, "coex")) {
        /* the driver's own log ring: its lines since it loaded (64 KB); or the
         * Wi-Fi/Bluetooth coexistence report */
        CFTypeRef v;

        kr = send_command(service, command);
        if (kr != KERN_SUCCESS) {
            fprintf(stderr, "%s failed: 0x%x%s\n", command, kr,
                    kr == kIOReturnNotPrivileged ? " (run with sudo)" : "");
            return 1;
        }
        v = IORegistryEntryCreateCFProperty(service, !strcmp(command, "log") ? CFSTR("RTW89 Log") :
                                            CFSTR("RTW89 Coex"), NULL, 0);
        if (v && CFGetTypeID(v) == CFStringGetTypeID()) {
            CFIndex n = CFStringGetMaximumSizeForEncoding(CFStringGetLength(v),
                                                          kCFStringEncodingUTF8) + 1;
            char *buf = malloc((size_t)n);

            if (buf && CFStringGetCString(v, buf, n, kCFStringEncodingUTF8))
                fputs(buf, stdout);
            free(buf);
        }
        if (v)
            CFRelease(v);
        return 0;
    }

    if (!strcmp(command, "awdl-rx-sample") || !strcmp(command, "awdl-rx-sample-stop")) {
        const bool start = !strcmp(command, "awdl-rx-sample");
        const struct ether_addr *peer = start && argc == 3 ? ether_aton(argv[2]) : NULL;

        if ((start && !peer) || (!start && argc != 2)) {
            fprintf(stderr, "usage: rtlairlinkctl awdl-rx-sample PEER_MAC|awdl-rx-sample-stop\n");
            return 2;
        }
        kr = send_request(service, command, NULL, NULL, peer ? peer->octet : NULL);
        if (kr != KERN_SUCCESS) {
            fprintf(stderr, "%s failed: 0x%x%s\n", command, kr,
                    kr == kIOReturnNotPrivileged ? " (run with sudo)" : "");
            return 1;
        }
        return 0;
    }

    if (!strcmp(command, "awdl-rssi")) {
        if (argc != 3 || (strcmp(argv[2], "on") && strcmp(argv[2], "off"))) {
            fprintf(stderr, "usage: rtlairlinkctl awdl-rssi on|off\n");
            return 2;
        }
        kr = send_command(service, !strcmp(argv[2], "on") ? "awdl-rssi-on" : "awdl-rssi-off");
        if (kr != KERN_SUCCESS) {
            fprintf(stderr, "awdl-rssi failed: 0x%x%s\n", kr,
                    kr == kIOReturnNotPrivileged ? " (run with sudo)" : "");
            return 1;
        }
        printf("AWDL action RSSI %s\n", argv[2]);
        return 0;
    }

    if (!strcmp(command, "awdl-turbo")) {
        if (argc != 3 || (strcmp(argv[2], "on") && strcmp(argv[2], "off"))) {
            fprintf(stderr, "usage: rtlairlinkctl awdl-turbo on|off\n");
            return 2;
        }
        kr = send_command(service, !strcmp(argv[2], "on") ? "awdl-turbo-on" : "awdl-turbo-off");
        if (kr != KERN_SUCCESS) {
            fprintf(stderr, "awdl-turbo failed: 0x%x%s\n", kr,
                    kr == kIOReturnNotPrivileged ? " (run with sudo)" : "");
            return 1;
        }
        printf("AWDL turbo %s\n", argv[2]);
        return 0;
    }

    if (!strcmp(command, "awdl-he")) {
        if (argc != 3 || (strcmp(argv[2], "on") && strcmp(argv[2], "off"))) {
            fprintf(stderr, "usage: rtlairlinkctl awdl-he on|off\n");
            return 2;
        }
        kr = send_command(service, !strcmp(argv[2], "on") ? "awdl-he-on" : "awdl-he-off");
        if (kr != KERN_SUCCESS) {
            fprintf(stderr, "awdl-he failed: 0x%x%s\n", kr,
                    kr == kIOReturnNotPrivileged ? " (run with sudo)" : "");
            return 1;
        }
        printf("AWDL experimental 802.11ax HE-SU %s\n", argv[2]);
        return 0;
    }

    if (!strcmp(command, "awdl-amsdu")) {
        const char *wire = NULL;
        if (argc == 3) {
            if (!strcmp(argv[2], "auto")) wire = "awdl-amsdu-auto";
            else if (!strcmp(argv[2], "3")) wire = "awdl-amsdu-3";
            else if (!strcmp(argv[2], "4")) wire = "awdl-amsdu-4";
            else if (!strcmp(argv[2], "5")) wire = "awdl-amsdu-5";
        }
        if (!wire) {
            fprintf(stderr, "usage: rtlairlinkctl awdl-amsdu auto|3|4|5\n");
            return 2;
        }
        kr = send_command(service, wire);
        if (kr != KERN_SUCCESS) {
            fprintf(stderr, "awdl-amsdu failed: 0x%x%s\n", kr,
                    kr == kIOReturnNotPrivileged ? " (run with sudo)" : "");
            return 1;
        }
        printf("AWDL TX A-MSDU cap %s\n", argv[2]);
        return 0;
    }

    if (!strcmp(command, "awdl-txop")) {
        if (argc != 3 || (strcmp(argv[2], "on") && strcmp(argv[2], "off"))) {
            fprintf(stderr, "usage: rtlairlinkctl awdl-txop on|off\n");
            return 2;
        }
        kr = send_command(service, !strcmp(argv[2], "on") ? "awdl-txop-on" : "awdl-txop-off");
        if (kr != KERN_SUCCESS) {
            fprintf(stderr, "awdl-txop failed: 0x%x%s\n", kr,
                    kr == kIOReturnNotPrivileged ? " (run with sudo)" : "");
            return 1;
        }
        printf("AWDL HE EDCA TXOP burst %s\n", argv[2]);
        return 0;
    }

    if (!strcmp(command, "awdl-coalesce")) {
        unsigned long us = 0;
        bool ok = false;
        if (argc == 3) {
            if (!strcmp(argv[2], "off")) {
                us = 0;
                ok = true;
            } else {
                char *end = NULL;
                us = strtoul(argv[2], &end, 10);
                ok = end && *end == '\0' && argv[2][0] != '\0' && us <= 500ul;
            }
        }
        if (!ok) {
            fprintf(stderr, "usage: rtlairlinkctl awdl-coalesce off|0..500\n");
            return 2;
        }
        kr = send_u32_command(service, "awdl-coalesce", CFSTR("RTW89AWDLCoalesceUS"),
                              (uint32_t)us);
        if (kr != KERN_SUCCESS) {
            fprintf(stderr, "awdl-coalesce failed: 0x%x%s\n", kr,
                    kr == kIOReturnNotPrivileged ? " (run with sudo)" : "");
            return 1;
        }
        printf("AWDL TX micro-coalescing %lu us\n", us);
        return 0;
    }

    if (!strcmp(command, "flush") && argc >= 3 &&
        (!strcmp(argv[2], "on") || !strcmp(argv[2], "off"))) {
        kr = send_command(service, !strcmp(argv[2], "on") ? "flush-on" : "flush-off");
        if (kr != KERN_SUCCESS) {
            fprintf(stderr, "flush failed: 0x%x%s\n", kr,
                    kr == kIOReturnNotPrivileged ? " (run with sudo)" : "");
            return 1;
        }
        printf("flush %s\n", argv[2]);
        return 0;
    }

    if (!strcmp(command, "rejoin") && argc >= 3 &&
        (!strcmp(argv[2], "on") || !strcmp(argv[2], "off"))) {
        kr = send_command(service, !strcmp(argv[2], "on") ? "rejoin-on" : "rejoin-off");
        if (kr != KERN_SUCCESS) {
            fprintf(stderr, "rejoin failed: 0x%x%s\n", kr,
                    kr == kIOReturnNotPrivileged ? " (run with sudo)" : "");
            return 1;
        }
        printf("rejoin %s\n", argv[2]);
        return 0;
    }

    if (!strcmp(command, "ax") && argc >= 3 &&
        (!strcmp(argv[2], "on") || !strcmp(argv[2], "off"))) {
        kr = send_command(service, !strcmp(argv[2], "on") ? "ax-on" : "ax-off");
        if (kr != KERN_SUCCESS) {
            fprintf(stderr, "ax failed: 0x%x%s\n", kr,
                    kr == kIOReturnNotPrivileged ? " (run with sudo)" : "");
            return 1;
        }
        printf("802.11ax %s from the next join\n", argv[2]);
        return 0;
    }

    if ((strcmp(command, "up") && strcmp(command, "down") && strcmp(command, "scan") &&
         strcmp(command, "join") && strcmp(command, "leave") && strcmp(command, "probe") &&
         strcmp(command, "drop")) ||
        (!strcmp(command, "join") && argc < 3)) {
        fprintf(stderr, "usage: rtlairlinkctl up|down|scan|join SSID|leave|status|log|coex|probe|drop|flush on|off|ax on|off|"
                        "rejoin on|off|awdl-rx-sample PEER_MAC|awdl-rssi on|off\n");
        return 2;
    }

    if (!strcmp(command, "join")) {
        /* Typed at the prompt, not on the command line, so the password does
         * not end up in the shell history or the process list. */
        char *pass = getpass("Wi-Fi password (Return for an open network): ");

        kr = send_request(service, command, argv[2], pass, NULL);
        memset(pass, 0, strlen(pass));
    } else {
        kr = send_command(service, command);
    }
    if (kr != KERN_SUCCESS) {
        fprintf(stderr, "%s failed: 0x%x%s\n", command, kr,
                kr == kIOReturnNotPrivileged ? " (run with sudo)" : " (see the kernel log)");
        if (!strcmp(command, "join"))
            fprintf(stderr, "is the network in the last scan (rtlairlinkctl scan), and is the "
                            "password 8 to 63 characters?\n");
        return 1;
    }

    if (!strcmp(command, "join")) {
        char state[32] = "";

        /* Authentication, association and the key handshake take a second or
         * two; a wrong password shows as the AP dropping us after a few more. */
        for (i = 0; i < 48; i++) {
            usleep(250 * 1000);
            get_string(service, CFSTR("RTW89 Link State"), state, sizeof(state));
            if (!strcmp(state, "connected") || (i > 4 && !strcmp(state, "down")))
                break;
        }
        print_link(service);
        if (!strcmp(state, "connected"))
            configure_interface(service);
        return strcmp(state, "connected");
    }
    if (!strcmp(command, "leave")) {
        printf("left the network\n");
        return 0;
    }
    if (!strcmp(command, "probe") || !strcmp(command, "drop")) {
        char state[32] = "";

        /* A probe is settled within a second. Coming back after a drop takes
         * a scan and a join: some ten seconds. */
        for (i = 0; i < (!strcmp(command, "drop") ? 120 : 6); i++) {
            usleep(250 * 1000);
            get_string(service, CFSTR("RTW89 Link State"), state, sizeof(state));
            if (i > 4 && !strcmp(state, "connected"))
                break;
        }
        send_command(service, "results");
        print_link(service);
        return strcmp(state, "connected");
    }

    if (!strcmp(command, "scan")) {
        /* A full scan takes a few seconds; poll until the kext says it is over. */
        for (i = 0; i < 60; i++) {
            usleep(500 * 1000);
            send_command(service, "results");
            if (!get_bool(service, CFSTR("RTW89 Scanning")))
                break;
        }
        if (i == 60)
            printf("scan still running after 30 s\n");
        print_results(service);
    } else {
        printf("radio %s\n", command);
    }
    return 0;
}
