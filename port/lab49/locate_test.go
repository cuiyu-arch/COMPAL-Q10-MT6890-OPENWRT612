package main

import (
	"fmt"
	"net/http"
	"net/http/httptest"
	"testing"
	"time"
)

func TestControlFallback(t *testing.T) {
	attempts = nil
	original := ctrlServers
	defer func() { ctrlServers = original }()
	svc := httptest.NewServer(http.HandlerFunc(func(w http.ResponseWriter, r *http.Request) {
		switch r.URL.Path {
		case "/hang/dataServer/getIpLocSP.php":
			<-r.Context().Done()
		case "/ok/dataServer/getIpLocSP.php":
			fmt.Fprint(w, "203.0.113.1|[]")
		default:
			fmt.Fprint(w, "<html>no service</html>")
		}
	}))
	defer svc.Close()
	ctrlServers = []string{svc.URL + "/hang", svc.URL, svc.URL + "/ok"}
	start := time.Now()
	base, info, err := fetchClient()
	if err != nil || base != ctrlServers[2] || info.IP != "203.0.113.1" || time.Since(start) > 3*time.Second {
		t.Fatal(base, info, err, time.Since(start))
	}
	if len(attempts) != 3 || attempts[0].Result != "timeout" || attempts[2].Index != 3 {
		t.Fatal(attempts)
	}
	ctrlServers = []string{svc.URL}
	if _, _, err := fetchClient(); err == nil {
		t.Fatal("accepted invalid location response")
	}
}
