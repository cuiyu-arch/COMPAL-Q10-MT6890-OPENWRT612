package main

import (
	"encoding/json"
	"os"
	"testing"
	"time"
)

// Run explicitly with the ARM64 test binary on the target board. No speed
// traffic, carrier commands, device identifiers or configuration changes.
func TestDeviceDiagnostics(t *testing.T) {
	if os.Getenv("Q10_CHECK_LINK") != "1" {
		t.Skip("requires live Q10 cellular link")
	}
	dev := cellular()
	if dev == "" {
		t.Fatal("no cellular data interface")
	}
	t0 := time.Now()
	check := checkNetwork(dev, ctrlServers[0])
	data, err := json.Marshal(check)
	if err != nil || check["after"] != dev || time.Since(t0) > 3*time.Second {
		t.Fatal("diagnostic timeout or link change")
	}
	for _, k := range []string{"dns", "v4", "v6", "control"} {
		if _, ok := check[k].(bool); !ok {
			t.Fatal(k)
		}
	}
	t.Log(string(data))
}
