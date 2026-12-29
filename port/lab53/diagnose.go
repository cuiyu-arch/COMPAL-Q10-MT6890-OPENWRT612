package main

import (
	"context"
	"encoding/json"
	"errors"
	"net"
	"net/url"
	"os"
	"strconv"
	"strings"
	"time"
)

// Save only outcomes and timings. Never include service replies, URLs,
// identifying modem fields or DNS answer addresses in the diagnostics.
type locateAttempt struct {
	Index  int    `json:"index"`
	Result string `json:"result"`
	MS     int64  `json:"ms"`
}

var attempts []locateAttempt

func getLocation(index int, endpoint string, timeout time.Duration) (string, error) {
	started := time.Now()
	body, err := httpGet(endpoint, timeout)
	status := "reply"
	var dnsErr *net.DNSError
	if errors.As(err, &dnsErr) {
		status = "dns"
	} else if os.IsTimeout(err) {
		status = "timeout"
	} else if err != nil {
		status = "connect"
	}
	attempts = append(attempts, locateAttempt{index + 1, status, time.Since(started).Milliseconds()})
	return body, err
}

func cellular() string {
	var call struct{ Ifname string }
	data, err := os.ReadFile("/tmp/q10/data-call.json")
	if err != nil || json.Unmarshal(data, &call) != nil || !strings.HasPrefix(call.Ifname, "ccmni") {
		return ""
	}
	idx, err := strconv.Atoi(strings.TrimPrefix(call.Ifname, "ccmni"))
	if err != nil || idx < 0 || idx > 20 || call.Ifname != "ccmni"+strconv.Itoa(idx) {
		return ""
	}
	iface, err := net.InterfaceByName(call.Ifname)
	if err != nil || iface.Flags&net.FlagUp == 0 {
		return ""
	}
	return call.Ifname
}

func checkNetwork(before, base string) object {
	after := cellular()
	result := object{"before": before, "after": after, "attempts": attempts}
	if after == "" {
		return result
	}
	ctx, cancel := context.WithTimeout(context.Background(), 1500*time.Millisecond)
	defer cancel()
	type sample struct {
		name string
		ok   bool
	}
	queue := make(chan sample, 4)
	go func() {
		addr, err := net.DefaultResolver.LookupIP(ctx, "ip4", "dlcv2.cnspeedtest.cn")
		queue <- sample{"dns", err == nil && len(addr) > 0}
	}()
	// Only TCP handshakes. A failed handshake does not establish an outage.
	targets := map[string]string{"v4": "223.5.5.5:443", "v6": "[2400:3200::1]:443"}
	if u, e := url.Parse(base); e == nil && u.Host != "" {
		targets["control"] = u.Host
	}
	for key, addr := range targets {
		go func(key, addr string) {
			c, err := (&net.Dialer{}).DialContext(ctx, "tcp", addr)
			if c != nil {
				c.Close()
			}
			queue <- sample{key, err == nil}
		}(key, addr)
	}
	for i := 0; i <= len(targets); i++ {
		v := <-queue
		result[v.name] = v.ok
	}
	return result
}

func finish(mode, before, base string) {
	if mode != "probe" {
		state := out["state"]
		out["state"] = "running"
		out["phase"] = "check"
		// A failed IP lookup has no network row. Preserve its failure reason
		// until status switches to "failed".
		save()
		out["diagnostic"] = checkNetwork(before, base)
		out["state"] = state
		delete(out, "phase")
	}
	save()
}
