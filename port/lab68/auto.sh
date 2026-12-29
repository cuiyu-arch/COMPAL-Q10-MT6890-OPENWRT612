# Only a manual 'auto' command creates a lease. Called under trial.lock.
lease=/tmp/q10-qdma-auto
history=/tmp/q10-qdma-last
now=$(cut -d. -f1 /proc/uptime)
healthy() {
    channel=$(awk '/^wan_channel=[23] / { print substr($1,13,1) }' /proc/q10_ppe_status)
    [ -n "$channel" ] && grep -q '^stage=4 .*binding_enabled=1$' /proc/q10_ppe_status &&
        [ "$(cat /tmp/q10-ppe-mode 2>/dev/null)" = active ] &&
        [ "$(uci -q get firewall.q10ppe.sqm)" = 0 ] &&
        [ "$(uci -q get openclash.config.enable)" != 1 ]
}
save_lease() {
    umask 077
    printf '%s %s %s %s\n' "$end" "$tries" "$retry" "$wan" > "$lease.$$" &&
        mv -f "$lease.$$" "$lease"
}
finish_auto() {
    rm -f "$lease"
    printf stop > "$proc"
}
case "${1:-status}" in
    auto)
        healthy || { echo 'PPE must be active with SQM and proxy disabled.' >&2;exit 1; }
        end=$((now+60)); tries=0; retry=0; wan=$channel
        printf 'auto %s 60' "$channel" > "$proc" || exit 1
        save_lease || { finish_auto;exit 1; }
        cat "$proc"
        exit 0 ;;
    watch)
        [ -s "$lease" ] || exit 0
        read -r end tries retry wan < "$lease" || exit 1
        status=$(cat "$proc") || exit 1
        case "$status" in *'automatic=1 '*) ;; *) rm -f "$lease";exit 0;; esac
        if [ "$now" -ge "$end" ]; then finish_auto;exit 0;fi
        if ! healthy || [ "$channel" != "$wan" ]; then
            finish_auto;exit 0
        fi
        case "$status" in *'enabled=1 '*) exit 0;; esac
        if [ "$retry" = 0 ]; then
            retry=$((now+3))
            save_lease || exit 1
            exit 0
        fi
        [ "$now" -ge "$retry" ] || exit 0
        # Stop the observer and require safe cleanup before a new hook.
        printf stop > "$proc" || exit 1
        status=$(cat "$proc") || exit 1
        umask 077
        printf '%s\n' "$status" > "$history"
        case "$status" in
            *'reason=qdma-completion-after-submit '*|*'reason=mdma-progress-after-submit '*|*'reason=ring-before-submit '*|*'reason=simulated-timeout-after-submit '*) ;;
            *) rm -f "$lease";exit 0;;
        esac
        if [ "$tries" -ge 2 ] || ! printf '%s\n' "$status" | awk '
          /^enabled=0 observing=0 pinned=0 / {ok=1}
          /^automatic=1 / {split($3,p,"="); split($4,r,"="); clean=(p[1]=="published_total" && r[1]=="retired_total" && p[2]==r[2])}
          /qdma_idle=1 ppe0_busy=0/ {idle=1}
          END {exit !(ok && clean && idle)}'; then
            rm -f "$lease";exit 0
        fi
        tries=$((tries+1));retry=0
        printf 'auto %s %s' "$channel" "$((end-now))" > "$proc" || { rm -f "$lease";exit 1; }
        save_lease || { finish_auto;exit 1; }
        logger -t q10-qdma "auto recovery $tries/2, see $history"
        exit 0 ;;
    stop) rm -f "$lease" ;;
esac
