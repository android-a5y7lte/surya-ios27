/*
 * ptop: the processor time each process took over SECONDS (default 10), the busiest first, as one line each, for
 * job lists and SSH alike: "where did the processors go while this ran" (a scroll, an app start) without top(1),
 * which the system image does not have. Times are user + system from proc_pidinfo(PROC_PIDTASKINFO), taken at the start
 * and at the end; a process started or ended in between is left out. The percentages are of one core, so 7 busy
 * cores make 700 %. kernel_task's figure includes the idle threads' time and is not work.
 *
 * usage: ptop [SECONDS [LINES]]
 */
#include <mach/mach_time.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

/* libproc.h and sys/proc_info.h are not in the iOS SDK: the three calls and the one structure used */
int proc_listpids(uint32_t type, uint32_t typeinfo, void *buffer, int buffersize);
int proc_pidinfo(int pid, int flavor, uint64_t arg, void *buffer, int buffersize);
int proc_name(int pid, void *buffer, uint32_t buffersize);
#define PROC_ALL_PIDS           1
#define PROC_PIDTASKINFO        4
struct proc_taskinfo {
	uint64_t pti_virtual_size, pti_resident_size, pti_total_user, pti_total_system, pti_threads_user, pti_threads_system;
	int32_t pti_policy, pti_faults, pti_pageins, pti_cow_faults, pti_messages_sent, pti_messages_received;
	int32_t pti_syscalls_mach, pti_syscalls_unix, pti_csw, pti_threadnum, pti_numrunning, pti_priority;
};

#define MAX_PROCS       2048

struct sample {
	int pid;
	uint64_t time;          /* Mach time units */
	int32_t csw;
	char name[64];
};

struct row {
	const struct sample *s;
	double ms;
	int32_t csw;
};

static int
take(struct sample *out)
{
	static int pids[MAX_PROCS];
	const int n = proc_listpids(PROC_ALL_PIDS, 0, pids, sizeof(pids)) / (int)sizeof(int);
	int k = 0;

	for (int i = 0; i < n && k < MAX_PROCS; i++) {
		struct proc_taskinfo ti;

		if (pids[i] < 0 || proc_pidinfo(pids[i], PROC_PIDTASKINFO, 0, &ti, sizeof(ti)) != (int)sizeof(ti)) {
			continue;
		}
		out[k].pid = pids[i];
		out[k].time = ti.pti_total_user + ti.pti_total_system;
		out[k].csw = ti.pti_csw;
		if (pids[i] == 0) {
			strcpy(out[k].name, "kernel_task");
		} else if (proc_name(pids[i], out[k].name, sizeof(out[k].name)) <= 0) {
			snprintf(out[k].name, sizeof(out[k].name), "?");
		}
		k++;
	}
	return k;
}

static int
busier(const void *a, const void *b)
{
	const double x = ((const struct row *)a)->ms, y = ((const struct row *)b)->ms;

	return x < y ? 1 : x > y ? -1 : 0;
}

int
main(int argc, char **argv)
{
	static struct sample before[MAX_PROCS], after[MAX_PROCS];
	static struct row rows[MAX_PROCS];
	const int seconds = argc > 1 && atoi(argv[1]) > 0 ? atoi(argv[1]) : 10;
	const int lines = argc > 2 && atoi(argv[2]) > 0 ? atoi(argv[2]) : 15;
	mach_timebase_info_data_t tb;
	double all = 0;
	int r = 0;

	mach_timebase_info(&tb);
	const int nb = take(before);
	sleep((unsigned)seconds);
	const int na = take(after);
	for (int i = 0; i < na; i++) {
		for (int j = 0; j < nb; j++) {
			if (before[j].pid != after[i].pid) {
				continue;
			}
			if (after[i].time > before[j].time) {
				rows[r].s = &after[i];
				rows[r].ms = (double)(after[i].time - before[j].time) * tb.numer / tb.denom / 1e6;
				rows[r].csw = after[i].csw - before[j].csw;
				if (after[i].pid != 0) {
					all += rows[r].ms;
				}
				r++;
			}
			break;
		}
	}
	qsort(rows, (size_t)r, sizeof(rows[0]), busier);
	printf("ptop: %d s: %.0f ms of processor time outside kernel_task (%.0f %% of one core)\n", seconds, all, all / seconds / 10);
	for (int i = 0; i < r && i < lines; i++) {
		printf("ptop: %8.0f ms %6.1f %% %7d switches  %s[%d]\n", rows[i].ms, rows[i].ms / seconds / 10, rows[i].csw,
		       rows[i].s->name, rows[i].s->pid);
	}
	return 0;
}
