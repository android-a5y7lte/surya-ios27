/*
 * ptop: the processor time each process took over SECONDS (default 10), the busiest first, as one line each, for
 * job lists and SSH alike: "where did the processors go while this ran" (a scroll, an app start) without top(1),
 * which the system image does not have. Times are user + system from proc_pidinfo(PROC_PIDTASKINFO), taken at the start
 * and at the end; a process started or ended in between is left out. The percentages are of one core, so 7 busy
 * cores make 700 %. kernel_task's figure includes the idle threads' time and is not work.
 *
 * ptop -t NAME [SECONDS [LINES]]: the threads of the processes called NAME instead, each with its name (pthread or
 * dispatch queue), its time over SECONDS and its last processor priority -- which thread of a busy process it is.
 *
 * ptop -c [SECONDS]: each processor's busy share over SECONDS (Mach's PROCESSOR_CPU_LOAD_INFO ticks), by cpu number,
 * so that a P core held full while the E cores idle shows.
 *
 * usage: ptop [SECONDS [LINES]] | ptop -t NAME [SECONDS [LINES]] | ptop -c [SECONDS]
 */
#include <mach/mach.h>
#include <mach/mach_time.h>
#include <mach/processor_info.h>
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
#define PROC_PIDTHREADINFO      5
#define PROC_PIDLISTTHREADS     6
struct proc_threadinfo {
	uint64_t pth_user_time, pth_system_time;
	int32_t pth_cpu_usage, pth_policy, pth_run_state, pth_flags, pth_sleep_time, pth_curpri, pth_priority, pth_maxpriority;
	char pth_name[64];
};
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

#define MAX_THREADS     512

struct thread_sample {
	int pid;
	uint64_t id;            /* the thread's handle from PROC_PIDLISTTHREADS */
	uint64_t ns, sys_ns;
	int32_t pri;
	char name[64];
};

static int
take_threads(const char *name, struct thread_sample *out)
{
	static int pids[MAX_PROCS];
	static uint64_t ids[MAX_THREADS];
	const int n = proc_listpids(PROC_ALL_PIDS, 0, pids, sizeof(pids)) / (int)sizeof(int);
	int k = 0;

	for (int i = 0; i < n; i++) {
		char pname[64] = "";

		if (pids[i] <= 0 || proc_name(pids[i], pname, sizeof(pname)) <= 0 || strcmp(pname, name) != 0) {
			continue;
		}
		const int nt = proc_pidinfo(pids[i], PROC_PIDLISTTHREADS, 0, ids, sizeof(ids)) / (int)sizeof(uint64_t);
		for (int t = 0; t < nt && k < MAX_THREADS; t++) {
			struct proc_threadinfo ti;

			if (proc_pidinfo(pids[i], PROC_PIDTHREADINFO, ids[t], &ti, sizeof(ti)) != (int)sizeof(ti)) {
				continue;
			}
			out[k].pid = pids[i];
			out[k].id = ids[t];
			out[k].ns = ti.pth_user_time + ti.pth_system_time;     /* nanoseconds already */
			out[k].sys_ns = ti.pth_system_time;
			out[k].pri = ti.pth_curpri;
			memcpy(out[k].name, ti.pth_name, sizeof(out[k].name));
			out[k].name[sizeof(out[k].name) - 1] = 0;
			k++;
		}
	}
	return k;
}

static int
threads(const char *name, int seconds, int lines)
{
	static struct thread_sample before[MAX_THREADS], after[MAX_THREADS];
	static struct row rows[MAX_THREADS];
	static struct sample label[MAX_THREADS];
	static double sys_ms[MAX_THREADS];
	double all = 0;
	int r = 0;

	const int nb = take_threads(name, before);
	sleep((unsigned)seconds);
	const int na = take_threads(name, after);
	for (int i = 0; i < na; i++) {
		for (int j = 0; j < nb; j++) {
			if (before[j].pid != after[i].pid || before[j].id != after[i].id) {
				continue;
			}
			if (after[i].ns > before[j].ns) {
				label[r].pid = after[i].pid;
				snprintf(label[r].name, sizeof(label[r].name), "%s", after[i].name[0] ? after[i].name : "(no name)");
				rows[r].s = &label[r];
				rows[r].ms = (double)(after[i].ns - before[j].ns) / 1e6;
				rows[r].csw = after[i].pri;
				sys_ms[r] = (double)(after[i].sys_ns - before[j].sys_ns) / 1e6;
				label[r].time = (uint64_t)r;     /* (the row's own index, for sys_ms after the sort) */
				all += rows[r].ms;
				r++;
			}
			break;
		}
	}
	qsort(rows, (size_t)r, sizeof(rows[0]), busier);
	printf("ptop: %s's threads, %d s: %.0f ms in %d busy threads of %d\n", name, seconds, all, r, na);
	for (int i = 0; i < r && i < lines; i++) {
		printf("ptop: %8.0f ms %6.1f %% (%3.0f %% in the kernel)  priority %3d  [%d] %s\n", rows[i].ms, rows[i].ms / seconds / 10,
		       rows[i].ms > 0 ? sys_ms[rows[i].s->time] * 100 / rows[i].ms : 0, rows[i].csw, rows[i].s->pid, rows[i].s->name);
	}
	return na == 0;
}

static int
take_cpus(natural_t *count, unsigned (*ticks)[CPU_STATE_MAX])
{
	processor_info_array_t info;
	mach_msg_type_number_t n;

	if (host_processor_info(mach_host_self(), PROCESSOR_CPU_LOAD_INFO, count, &info, &n) != KERN_SUCCESS) {
		return -1;
	}
	for (natural_t c = 0; c < *count && c < 64; c++) {
		for (int s = 0; s < CPU_STATE_MAX; s++) {
			ticks[c][s] = (unsigned)info[c * CPU_STATE_MAX + s];
		}
	}
	vm_deallocate(mach_task_self(), (vm_address_t)info, n * sizeof(integer_t));
	return 0;
}

static int
cpus(int seconds)
{
	static unsigned before[64][CPU_STATE_MAX], after[64][CPU_STATE_MAX];
	natural_t nb = 0, na = 0;
	char line[512];
	int at;

	if (take_cpus(&nb, before) < 0) {
		printf("ptop: host_processor_info failed\n");
		return 1;
	}
	sleep((unsigned)seconds);
	if (take_cpus(&na, after) < 0) {
		return 1;
	}
	at = snprintf(line, sizeof(line), "ptop: processors busy over %d s:", seconds);
	for (natural_t c = 0; c < na && c < nb && c < 64; c++) {
		const unsigned busy = (after[c][CPU_STATE_USER] - before[c][CPU_STATE_USER]) + (after[c][CPU_STATE_SYSTEM] -
		    before[c][CPU_STATE_SYSTEM]) + (after[c][CPU_STATE_NICE] - before[c][CPU_STATE_NICE]);
		const unsigned all = busy + (after[c][CPU_STATE_IDLE] - before[c][CPU_STATE_IDLE]);

		at += snprintf(line + at, sizeof(line) - (size_t)at, " cpu%u %u %%", c, all ? busy * 100 / all : 0);
	}
	printf("%s\n", line);
	return 0;
}

int
main(int argc, char **argv)
{
	if (argc > 1 && strcmp(argv[1], "-c") == 0) {
		return cpus(argc > 2 && atoi(argv[2]) > 0 ? atoi(argv[2]) : 10);
	}
	if (argc > 2 && strcmp(argv[1], "-t") == 0) {
		return threads(argv[2], argc > 3 && atoi(argv[3]) > 0 ? atoi(argv[3]) : 10, argc > 4 && atoi(argv[4]) > 0 ? atoi(argv[4]) : 15);
	}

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
