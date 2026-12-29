/* QEMU-only routed UDP exercise. One socket pair per 5-tuple. */
#define _GNU_SOURCE
#include <arpa/inet.h>
#include <assert.h>
#include <fcntl.h>
#include <poll.h>
#include <sched.h>
#include <stdio.h>
#include <time.h>
#include <unistd.h>

static long usec(void)
{
	struct timespec t;
	assert(clock_gettime(CLOCK_MONOTONIC, &t) == 0);
	return t.tv_sec * 1000000L + t.tv_nsec / 1000;
}

static int endpoint(const char *ns, int port, const char *peer)
{
	int fd = open(ns, O_RDONLY);
	assert(fd >= 0 && setns(fd, CLONE_NEWNET) == 0);
	close(fd);
	int s = socket(AF_INET, SOCK_DGRAM, 0);
	struct sockaddr_in addr = { .sin_family=AF_INET, .sin_port=htons(port) };
	assert(bind(s, (void *)&addr, sizeof(addr)) == 0);
	assert(inet_pton(AF_INET, peer, &addr.sin_addr) == 1);
	assert(connect(s, (void *)&addr, sizeof(addr)) == 0);
	return s;
}

static void warm(int tx, int rx)
{
	struct pollfd p = { rx, POLLIN, 0 };
	char c;
	assert(send(tx, "X", 1, 0) == 1);
	assert(poll(&p, 1, 1200) == 1 && recv(rx, &c, 1, 0) == 1);
}

int main(void)
{
	int from = endpoint("/var/run/netns/wan", 29001, "192.0.2.2");
	int small = endpoint("/var/run/netns/wan", 29002, "192.0.2.2");
	int to = endpoint("/var/run/netns/lan", 29001, "198.51.100.2");
	int probe = endpoint("/var/run/netns/lan", 29002, "198.51.100.2");
	char buf[1200] = {0};
	for (int i=0; i<6; i++) {
		warm(to, from);
		warm(from, to);
		warm(probe, small);
		warm(small, probe);
		usleep(50000);
	}
	/* Establish a bulk baseline before overloading the 40 ms byte guard.
	 * Consume these packets before measuring the sparse probe. */
	for (int i=0; i<10; i++) {
		assert(send(from, buf, sizeof(buf), 0)==sizeof(buf));
		assert(recv(to, buf, sizeof(buf), 0)==sizeof(buf));
		usleep(10000);
	}
	long start = usec();
	for (int i=0; i<140; i++)
		assert(send(from, buf, sizeof(buf), 0) == sizeof(buf));
	long inject = usec();
	assert(send(small, buf, 32, 0) == 32);
	struct pollfd p[2] = {{to, POLLIN, 0}, {probe, POLLIN, 0}};
	int received=0, ahead=-1;
	long wait=-1, last=start;
	while (poll(p, 2, 250)>0 && usec()-start<2000000) {
		if (p[0].revents & POLLIN) {
			assert(recv(to, buf, sizeof(buf), 0) == sizeof(buf));
			received++;
			last=usec();
		}
		if (p[1].revents & POLLIN) {
			assert(recv(probe, buf, sizeof(buf), 0) == 32);
			ahead=received;
			wait=usec()-inject;
		}
	}
	printf("UDP burst 140 x 1200 bytes, received=%d probe_after=%d probe_wait_us=%ld last_bulk_us=%ld\n",
	       received, ahead, wait, last-inject);
	/* A sparse datagram arrived while more than ten bulk packets remained.
	 * The 40 ms LAN byte guard bounds the tail. Check actual pacing. */
	return !(ahead>=0 && received>ahead+10 && last-inject>8000);
}
