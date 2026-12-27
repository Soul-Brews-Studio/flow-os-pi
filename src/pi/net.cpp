// The Ethernet port, if this board has one. It gets its address from the network (DHCP), each time that a cable is plugged in.
#include "pi.h"
#include <circle/net/netsubsystem.h>
#include <circle/sched/scheduler.h>
#include <string.h>

static CNetSubSystem *cable;

struct link net_link(CNetSubSystem *net)
{
    struct link l = { };
    if (!net) return l;
    const CMACAddress *mac = net->GetNetDeviceLayer()->GetMACAddress();
    if (!mac) return l;
    const u8 *m = mac->Get();
    l.there = true;
    text(l.mac, sizeof l.mac, "%02x:%02x:%02x:%02x:%02x:%02x", m[0], m[1], m[2], m[3], m[4], m[5]);
    l.up = net->GetNetDeviceLayer()->IsRunning();
    const u8 *ip = net->GetConfig()->GetIPAddress()->Get();
    if (net->IsRunning()) text(l.address, sizeof l.address, "%d.%d.%d.%d", ip[0], ip[1], ip[2], ip[3]);
    return l;
}

struct link net_cable(void) { return net_link(cable); }
CNetSubSystem *cable_net(void) { return cable && cable->IsRunning() ? cable : NULL; }

static void tell_change(const char *what, const struct link *is, struct link *was)
{
    if (is->up != was->up) say("%s: %s", what, is->up ? "connected" : "not connected");
    if (*is->address && strcmp(is->address, was->address)) say("%s: this Pi is http://%s", what, is->address);
    *was = *is;
}

class Status : public CTask                                    // for the log and the second line on the screen
{
public:
    Status(void) { SetName("status"); }
    void Run(void) override
    {
        struct link had_cable = { }, had_air = { };
        for (;; let_others(250)) {
            struct link c = net_cable();
            struct air a = wifi_air();
            struct mic m = mic();
            tell_change("ethernet", &c, &had_cable);
            tell_change("wifi", &a.link, &had_air);
            char wire[50] = "", air[80] = "OFF", line[CONSOLE_COLUMNS];
            if (HAS_ETHERNET) text(wire, sizeof wire, "ETHERNET: %s   ", *c.address ? c.address : c.up ? "ASKS FOR AN ADDRESS" : "NO CABLE");
            else if (!a.wanted) text(air, sizeof air, "NEEDS wifi_name IN flow.txt");   // the only way into a network
            if (a.wanted) text(air, sizeof air, "%s %s", settings.wifi_name, *a.link.address ? a.link.address : a.refused ? "REFUSED THE PASSWORD" : a.state);
            if (char *chip = strstr(m.name, " (")) *chip = 0;  // the HAT's. The log and the page name it
            char who[80], ssh[100] = "";
            if (remote_inside(who, sizeof who)) text(ssh, sizeof ssh, "SSH: %s   ", who);
            text(line, sizeof line, "%s%sWI-FI: %s   MIC: %s", ssh, wire, air, m.there ? m.name : "NONE");
            picture_status(line);
        }
    }
};

class Opens : public CTask
{
public:
    Opens(CNetSubSystem *n) : net(n) { SetName("opens"); }
    void Run(void) override
    {
        while (!net->IsRunning()) let_others(100);
        web_start(net);
        remote_start(net);
    }

private:
    CNetSubSystem *net;
};

void net_opens(CNetSubSystem *net) { new Opens(net); }

void net_start(void)
{
    new Status;
    if (!HAS_ETHERNET) return;
    cable = new CNetSubSystem(0, 0, 0, 0, settings.name, NetDeviceTypeEthernet);
    if (cable->Initialize(FALSE)) {
        net_opens(cable);
    } else {
        say("ethernet: the port does not work");
        cable = NULL;
    }
}
