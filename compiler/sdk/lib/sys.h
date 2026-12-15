#ifndef SYS_H
#define SYS_H

#include "types.h"
#include "app/events.h"
#include "icons.h"
#include "config_query.h"
#include "memory.h"

#ifdef __cplusplus
extern "C" {
#endif
	static inline	uint32_t	syscall(uint32_t number, uint32_t a0, uint32_t a1, uint32_t a2, uint32_t a3)
	{
		register uint32_t _r0 __asm__("r0") = (uint32_t)(a0);
		register uint32_t _r1 __asm__("r1") = (uint32_t)(a1);
		register uint32_t _r2 __asm__("r2") = (uint32_t)(a2);
		register uint32_t _r3 __asm__("r3") = (uint32_t)(a3);
		register uint32_t _r7 __asm__("r7") = (uint32_t)(number);
		__asm__ volatile(
			"svc #0"
			: "+r"(_r0)
			: "r"(_r1), "r"(_r2), "r"(_r3), "r"(_r7)
			: "memory", "cc"
		);
		return (uint32_t)_r0;                                             
	}

	typedef enum
	{
		O_READ=1,
		O_WRITE=2,
		O_CREATE=4,
		O_APPEND=8,
		O_TRUNC=16
	}	file_open_mode;

	typedef enum
	{
		SEEK_SET,
		SEEK_CUR,
		SEEK_END
	}	e_seek_directive;


	typedef enum
	{
		SYS_EXIT,
		SYS_READ,
		SYS_WRITE,
		SYS_OPEN,
		SYS_CLOSE,
		SYS_LSEEK,
		SYS_UNAME,
		SYS_GETDENTS,
		SYS_RENAME,
		SYS_MKDIR,
		SYS_RMDIR,
		SYS_REMOVE,
		SYS_SBRK,
		SYS_SURFACE_CREATE,
		SYS_SURFACE_UPDATE,
		SYS_GET_TIME,
		SYS_RANDOM,
		SYS_EXEC,
		SYS_KILL,
		SYS_PSTATE,
		SYS_EVTPOP,
		SYS_THREAD_CREATE,
		SYS_THREAD_JOIN,
		SYS_THREAD_DESTROY,
		SYS_THREAD_KILL,
		SYS_THREAD_EXIT,
		SYS_TERMINAL_INPUT,
		SYS_QUERY_ICON,
		SYS_QUERY_CONFIG,
		SYS_SET_CONFIG,


		TMP_TOTAL_SYSCALL_COUNT // do not remove me
	}   e_syscall_indexes;

	#define TOTAL_SYSCALL_COUNT	(TMP_TOTAL_SYSCALL_COUNT + 1)

	#define PROC_READY			0
	#define PROC_RUNNING		1
	#define PROC_BLOCKED		2
	#define PROC_SLEEPING		3
	#define PROC_ZOMBIE			4
	#define PROC_CRASHED		5

	static inline void __attribute__((noreturn)) exit(int ret_code)
	{
		syscall(SYS_EXIT, (uint32_t)ret_code, (uint32_t)0, (uint32_t)0, (uint32_t)0);
		while(1);
	}

	static inline int	read(int fd, char *buffer, uint32_t count)
	{
		int ret;
		if (count == 0)
			return 0;
		do
			ret = (int)syscall(SYS_READ, (uint32_t)fd, (uint32_t)buffer, count, (uint32_t)0);
		while (fd == 0 && ret == -2);
		return ret;
	}

	static inline int	write(int fd, const char *buffer, uint32_t count)
	{
		return (int)syscall(SYS_WRITE, (uint32_t)fd, (uint32_t)buffer, count, (uint32_t)0);
	}

	static inline int	open(const char *path, uint32_t flags)
	{
		return (int)syscall(SYS_OPEN, (uint32_t)path, (uint32_t)flags, (uint32_t)0, (uint32_t)0);
	}

	static inline int	close(int fd)
	{
		return (int)syscall(SYS_CLOSE, (uint32_t)fd, (uint32_t)0, (uint32_t)0, (uint32_t)0);
	}

	static inline int	lseek(int fd, size_t offset, e_seek_directive whence)
	{
		return (int)syscall(SYS_LSEEK, (uint32_t)fd, (uint32_t)offset, (uint32_t)whence, (uint32_t)0);
	}

	static inline int	uname(char *buffer, uint32_t buffer_len)
	{
		return (int)syscall(SYS_UNAME, (uint32_t)buffer, buffer_len, (uint32_t)0, (uint32_t)0);
	}

	static inline int	getdents(const char *path, char **entries, uint32_t buffer_len)
	{
		return (int)syscall(SYS_GETDENTS, (uint32_t)path, (uint32_t)entries, buffer_len, (uint32_t)0);
	}

	static inline int	rename(const char *old_path, const char *new_path)
	{
		return (int)syscall(SYS_RENAME, (uint32_t)old_path, (uint32_t)new_path, (uint32_t)0, (uint32_t)0);
	}

	static inline int	mkdir(const char *path)
	{
		return (int)syscall(SYS_MKDIR, (uint32_t)path, (uint32_t)0, (uint32_t)0, (uint32_t)0);
	}

	static inline int	rmdir(const char *path)
	{
		return (int)syscall(SYS_RMDIR, (uint32_t)path, (uint32_t)0, (uint32_t)0, (uint32_t)0);
	}

	static inline int	remove(const char *path)
	{
		return (int)syscall(SYS_REMOVE, (uint32_t)path, (uint32_t)0, (uint32_t)0, (uint32_t)0);
	}

	static inline int	surface_create(uint32_t width, uint32_t height, uint8_t **surface, int *pitch)
	{
		return (int)syscall(SYS_SURFACE_CREATE, width, height, (uint32_t)surface, (uint32_t)pitch);
	}

	static inline int	surface_update(uint8_t *surface)
	{
		return (int)syscall(SYS_SURFACE_UPDATE, (uint32_t)surface, (uint32_t)0, (uint32_t)0, (uint32_t)0);
	}

	static inline int	surface_update_region(uint8_t *surface, uint32_t x, uint32_t y,
		uint32_t width, uint32_t height)
	{
		if (!surface || x > 0xFFFFu || y > 0xFFFFu ||
			width > 0xFFFFu || height > 0xFFFFu || !width || !height)
			return -1;
		return (int)syscall(SYS_SURFACE_UPDATE, (uint32_t)surface,
			(x << 16) | y, (height << 16) | width, 1);
	}

	static inline void	*sbrk(size_t increment)
	{
		return (void *)syscall(SYS_SBRK, increment, (uint32_t)0, (uint32_t)0, (uint32_t)0);
	}

	static inline uint64_t	time(void *timezone)
	{
		uint64_t output = 0;
		syscall(SYS_GET_TIME, (uint32_t)timezone, (uint32_t)&output, (uint32_t)0, (uint32_t)0);
		return output;
	}

	static inline uint32_t	clock(void)
	{
		return syscall(SYS_GET_TIME, (uint32_t)0, (uint32_t)1, (uint32_t)0, (uint32_t)0);
	}

	static inline uint32_t	random_u32(void)
	{
		return syscall(SYS_RANDOM, (uint32_t)0, (uint32_t)0, (uint32_t)0, (uint32_t)0);
	}

	static inline uint32_t	exec(const char *path, const char **argv)
	{
		return syscall(SYS_EXEC, (uint32_t)path, (uint32_t)argv, (uint32_t)0, (uint32_t)0);
	}

	static inline uint32_t	exec_stdio(const char *path, const char **argv, const int stdio_fds[3])
	{
		return syscall(SYS_EXEC, (uint32_t)path, (uint32_t)argv, (uint32_t)stdio_fds, (uint32_t)0);
	}

	static inline int terminal_input(uint32_t pid, int key)
	{
		return (int)syscall(SYS_TERMINAL_INPUT, pid, (uint32_t)key, 0, 0);
	}

	static inline uint32_t	kill(uint32_t pid, int code)
	{
		return syscall(SYS_KILL, (uint32_t)pid, (uint32_t)code, (uint32_t)0, (uint32_t)0);
	}

	static inline uint32_t	pstate(uint32_t pid)
	{
		return syscall(SYS_PSTATE, (uint32_t)pid, (uint32_t)0, (uint32_t)0, (uint32_t)0);
	}

	static inline uint32_t	evtpop(event_t *out)
	{
		return syscall(SYS_EVTPOP, (uint32_t)out, (uint32_t)0, (uint32_t)0, (uint32_t)0);
	}

	typedef uint32_t	thread_t;
	typedef void (*thread_function_t)(void);

	static __attribute__((noreturn, noinline, used)) void __sdk_thread_trampoline(thread_function_t function)
	{
		function();
		syscall(SYS_THREAD_EXIT, 0, 0, 0, 0);
		for (;;)
			__asm__ volatile("wfe");
	}

	static inline thread_t thread_create(thread_function_t function)
	{
		thread_t thread;
		if (!function)
			return 0;
		thread = syscall(SYS_THREAD_CREATE, (uint32_t)(uintptr_t)function,
			(uint32_t)(uintptr_t)&__sdk_thread_trampoline, 0, 0);
		return thread == (thread_t)-1 ? 0 : thread;
	}

	static inline int thread_join(thread_t thread)
	{
		int status;
		if (!thread)
			return -1;
		do
		{
			status = (int)syscall(SYS_THREAD_JOIN, thread, 0, 0, 0);
			if (status < 0)
				return status;
		} while (status == 0);
		return 0;
	}

	static inline int thread_destroy(thread_t thread)
	{
		return thread?(int)syscall(SYS_THREAD_DESTROY, thread, 0, 0, 0):-1;
	}

	static inline int thread_kill(thread_t thread)
	{
		return thread?(int)syscall(SYS_THREAD_KILL, thread, 0, 0, 0):-1;
	}

	static inline int query_icon(const char *name, t_icon *out)
	{
		if (!name || !out)
			return -1;
		// Initialize out to {0} for automatic allocation, or provide a writable
		// buffer in out->data with its capacity in out->size. The allocated
		// buffer belongs to the caller and must be freed with free().
		
		if (out->data && out->size)
			return (int)syscall(SYS_QUERY_ICON, (uint32_t)(uintptr_t)name, (uint32_t)(uintptr_t)out, 0, 0);
		
		out->data = 0;
		out->size = 0;
		int result = (int)syscall(SYS_QUERY_ICON, (uint32_t)(uintptr_t)name, (uint32_t)(uintptr_t)out, 0, 0);
		if (result != -2 || !out->size)
			return result;
		
		void *data = malloc(out->size);
		if (!data)
			return -1;
		
		size_t capacity = out->size;
		out->data = data;
		out->size = capacity;
		result = (int)syscall(SYS_QUERY_ICON, (uint32_t)(uintptr_t)name, (uint32_t)(uintptr_t)out, 0, 0);
		if (result)
		{
			free(data);
			out->data = 0;
			out->size = 0;
		}
		return result;
	}

	static inline int query_config(const char *key, t_config_value *out)
	{
		return (int)syscall(SYS_QUERY_CONFIG, (uint32_t)key, (uint32_t)out, 0, 0);
	}

	static inline int set_config(const char *key, const char *value)
	{
		return (int)syscall(SYS_SET_CONFIG, (uint32_t)key, (uint32_t)value, 0, 0);
	}

#ifdef __cplusplus
}
#endif

#endif
