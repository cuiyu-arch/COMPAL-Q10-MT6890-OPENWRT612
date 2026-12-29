/* Opt-in, bounded, root-only Lab57 event snapshots. No packet or client logs. */
#define _GNU_SOURCE
#include <sys/file.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <fcntl.h>
#include <unistd.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifndef STORE
#define STORE "/etc/q10/lab56-diag"
#define RAM "/tmp/q10-wifi56"
#define PROC "/proc"
#endif
#define DAY 86400
#define VALID_TIME 1735689600LL

static int atomic_file(const char *name, const char *data, size_t len)
{
	int fd = open(".next", O_WRONLY|O_CREAT|O_TRUNC|O_NOFOLLOW, 0600);
	if (fd < 0) return -1;
	int rc = write(fd, data, len) == (ssize_t)len && !fsync(fd);
	if (close(fd) || !rc || rename(".next", name)) {
		unlink(".next");
		return -1;
	}
	fd = open(".", O_RDONLY|O_DIRECTORY);
	if (fd < 0) return -1;
	rc = fsync(fd);
	close(fd);
	return rc;
}

/* Use file contents, not mtime, for the lease. A reboot must not renew it. */
static long long readnum(const char *name)
{
	long long n = 0;
	FILE *f = fopen(name, "r");
	if (!f) return errno == ENOENT ? -1 : 0;
	if (fscanf(f, "%lld", &n) != 1 || n < 0) n = 0;
	fclose(f);
	return n;
}
static void copy_tail(FILE *dst, const char *name, size_t limit)
{
	char buf[20480];
	FILE *f = fopen(name, "r");
	if (!f) return;
	if (fseek(f, 0, SEEK_END) == 0 && ftell(f) > (long)limit) {
		if (fseek(f, -(long)limit, SEEK_END) || !fgets(buf, sizeof(buf), f)) {
			fclose(f); return;
		}
	} else rewind(f);
	size_t n = fread(buf, 1, limit, f);
	fwrite(buf, 1, n, dst);
	fclose(f);
}
static int snapshot(const char *kind, long long now)
{
	struct statvfs fs;
	if (statvfs(".", &fs) || (unsigned long long)fs.f_bavail * fs.f_frsize < (8u<<20))
		return 3;
	char name[40], chosen[40] = {0}, buf[32768], line[4096];
	long long oldest = now + 1;
	const char *group = !strcmp(kind, "cell") ? "cell" : !strcmp(kind, "load") ? "load" :
			    !strcmp(kind, "usb") ? "usb" :
			    !strcmp(kind, "wifi") ? "wifi" : "ppe";
	for (int i=0; i<4; i++) {
		snprintf(name, sizeof(name), "%s-%d.log", group, i);
		long long t = readnum(name);
		if (t < oldest) { oldest=t; strcpy(chosen, name); }
	}
	if (!*chosen) return 3;
	FILE *s = fmemopen(buf, sizeof(buf), "w");
	if (!s) return 1;
	fprintf(s, "%lld Lab57 %s\n", now, kind);
	fputs("uptime ", s); copy_tail(s, PROC "/uptime", 100);
	fputs("faults\n", s); copy_tail(s, PROC "/q10_ppe_faults", 4096);
	/* Exact allowlist. Never save addresses, packet contents or raw syslog. */
	FILE *f = fopen(PROC "/q10_ppe_status", "r");
	if (f) {
		const char *keys = " stage paused wan_channel edma_rx lan_queued edma_drops hard_drop soft_drop hard_close hard_identity hard_other close_early close_late tcp_closed_drop channel_miss ct_miss bad_output bad_meta bad_foe med_rejected closed6 drain6 usb_disconnect usb_retired usb_skip usb_late fw4_retired fw4_skip fw4_late track_miss usb_flood usb_grace usb_fallback recent6 retired6 budget6 race6 usb_sw usb_mark usb_nat usb_misc other_policy usb_offline usb_bidir short6 full0 full1 up_plan up_match4 up_match6 up_miss up_pressure up_q0 up_q1 up_q2 up_q3 up_probe peer_fail syn_first syn_paired syn_slow_retry syn_conflict syn_sum_ms wifi_left wifi_retired wifi_skip wifi_late wifi_blocked wifi_busy wifi_bound wifi_queued wifi_ip_bytes ppe_ip_bytes ct_ip_bytes flow_stalls syn_retry syn_slow quic_advance quic_advanced_bind ";
		while (fgets(line, sizeof(line), f)) {
			for (char *tok=strtok(line," \n"); tok; tok=strtok(NULL," \n")) {
				char key[68]; unsigned long long value;
				if (sscanf(tok, "%63[a-z0-9_]=%llu", key+1,&value)!=2) continue;
				key[0]=' '; strcat(key," ");
				if (strstr(keys,key)) fprintf(s,"%s%llu\n",key,value);
			}
		}
		fclose(f);
	}
	fputs("cell\n", s); copy_tail(s, RAM "/cell", 1536);
	fputs("wifi\n", s); copy_tail(s, RAM "/timeline", 20480);
	long size=ftell(s);
	if (fclose(s) || size<=0 || size>=(long)sizeof(buf)) return 1;
	return atomic_file(chosen,buf,size) ? 1 : 0;
}
int main(int argc, char **argv)
{
	const char *op=argc==2?argv[1]:"status";
	long long now=time(NULL);
	umask(077);
	int command_on=!strcmp(op,"on"), command_off=!strcmp(op,"off");
	int state=command_on || command_off || !strcmp(op,"status") || !strcmp(op,"init");
	if (!state && strcmp(op,"cell") && strcmp(op,"usb") && strcmp(op,"wifi") &&
	    strcmp(op,"ppe") && strcmp(op,"load")) return 2;
	if (command_on && now<VALID_TIME) return 2;
	if ((command_on || command_off) && mkdir(STORE,0700) && errno!=EEXIST) return 1;
	if (chdir(STORE)) {
		if (errno!=ENOENT) return 1;
		if (!state) return 2;
		puts("flash_active=0 flash_remaining=0");
		return 0;
	}
	int lock=open(".",O_RDONLY|O_DIRECTORY);
	if (lock<0 || flock(lock,LOCK_EX)) return 1;
	long long start=readnum("start");
	if (command_on || command_off) {
		start=command_off?0:now;
		char value[40];
		int n=snprintf(value,sizeof(value),"%lld\n",start);
		if (atomic_file("start",value,n)) return 1;
	}
	int active=start>=VALID_TIME && now>=start && now-start<DAY;
	if (state) {
		printf("flash_active=%d flash_remaining=%lld\n",active,active?start+DAY-now:0LL);
		return 0;
	}
	return active?snapshot(op,now):2;
}
