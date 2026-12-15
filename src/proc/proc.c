#include "proc/proc.h"

extern void		start_first_process(t_process *proc);
uint32_t	current_pid = 0;
static t_process *retired_processes = 0;
static t_process *retired_processes_tail = 0;

void	*alloc_pages(size_t pages)
{
	size_t	bytes;
	void	*raw;
	uintptr_t aligned;

	if (pages == 0 || pages > (((size_t)-1) - PAGE_SIZE - sizeof(void *)) / PAGE_SIZE)
		return 0;
	bytes = pages * PAGE_SIZE;
	raw = calloc(1, bytes + PAGE_SIZE + sizeof(void *));
	if (!raw)
		return 0;
	aligned = ((uintptr_t)raw + PAGE_SIZE - 1) & ~((uintptr_t)PAGE_SIZE - 1);
	*(void **)(aligned + bytes) = raw;
	return (void *)aligned;
}

void	free_pages(void *address, size_t pages)
{
	if (address && pages)
		kfree(*(void **)((uintptr_t)address + pages * PAGE_SIZE));
}

void process_retire(t_process *p)
{
	if (!p) return;
	p->next = 0;
	if (retired_processes_tail)
		retired_processes_tail->next = p;
	else
		retired_processes = p;
	retired_processes_tail = p;
}

void process_reap_retired(void)
{
	t_process *p;
	while ((p = retired_processes) != 0)
	{
		if (p == current_process) return;
		retired_processes = p->next;
		if (!retired_processes) retired_processes_tail = 0;
		if (p->is_thread)
		{
			mmu_unmap_range(&p->address_space, p->user_stack, USER_STACK_PAGES * PAGE_SIZE);
			mmu_unmap_range(&p->address_space, p->kernel_stack, KERNEL_STACK_PAGES * PAGE_SIZE);
		}
		else
			address_space_destroy(&p->address_space);
		if (p->surface_snapshot) free_pages((void *)(uintptr_t)p->surface_snapshot, (p->surface_size + PAGE_SIZE - 1) / PAGE_SIZE);
		if (p->surface_addr) free_pages((void *)(uintptr_t)p->surface_addr, (p->surface_size + PAGE_SIZE - 1) / PAGE_SIZE);
		if (p->image_allocation) kfree(p->image_allocation);
		if (p->user_stack) free_pages(p->user_stack, USER_STACK_PAGES);
		if (p->kernel_stack) free_pages(p->kernel_stack, KERNEL_STACK_PAGES);
		kfree(p);
	}
}

void	check_stack_canary(t_process *p)
{
	if (!p || !p->kernel_stack)
		return;
	uint32_t *base = (uint32_t *)p->kernel_stack;
	if (base[0] != STACK_CANARY)
	{
		log("!! STACK OVERFLOW on %s: canary=0x%x\n", LOG_ERROR, p->proc_name, base[0]);
		panic("PROCESS: kernel stack corruption\n");
	}
}

void	prepare_initial_stack(t_process *p, void (*entry)(void))
{
	uint32_t *stack;
	uint32_t entry_address;
	uint32_t instruction_state;

	entry_address = (uint32_t)(uintptr_t)entry;
	instruction_state = (entry_address & 1u) ? (1u << 5) : 0;
	stack = (uint32_t *)p->kernel_stack + (KERNEL_STACK_PAGES * PAGE_SIZE / sizeof(uint32_t));
	stack -= IRQ_FRAME_WORDS;
	
	((uint32_t *)p->kernel_stack)[0] = STACK_CANARY;
	

	if (p->mode == PROCESS_USER)
		stack[0] = 0x10 | instruction_state;
	else
		stack[0] = 0x53 | instruction_state;

	for (int i = 1; i <= 13; i++)
		stack[i] = 0;

	stack[14] = entry_address & ~1u;

	p->irq_sp = (uint32_t)stack;
	p->user_lr = 0;
}

int process_context_valid(t_process *p)
{
	uint32_t	low;
	uint32_t	high;
	uint32_t	*f;
	uint32_t	mode;

	if (!p || !p->kernel_stack || !p->irq_sp)
		return 0;

	low  = (uint32_t)p->kernel_stack;
	high = low + KERNEL_STACK_PAGES * PAGE_SIZE;

	if (p->irq_sp < low || p->irq_sp > high - IRQ_FRAME_SIZE || (p->irq_sp & 3))
		return 0;

	if (p->user_sp & 3)
		return 0;
	if (p->mode != PROCESS_KERNEL && p->mode != PROCESS_USER)
		return 0;

	if (p->mode == PROCESS_USER)
	{
		uint32_t user_low;
		uint32_t user_high;

		if (!p->user_stack)
			return 0;
		user_low  = (uint32_t)p->user_stack;
		user_high = user_low + USER_STACK_PAGES * PAGE_SIZE;
		if (p->user_sp < user_low + 4 || p->user_sp > user_high)
			return 0;
	}
	else
	{
		if (p->user_sp < low + 4 || p->user_sp > high)
			return 0;
	}

	f	= (uint32_t *)p->irq_sp;
	mode = f[0] & 0x1f;

	if (p->mode == PROCESS_KERNEL && mode != 0x13)
		return 0;
	if (p->mode == PROCESS_USER && mode != 0x1f && mode != 0x10)
		return 0;

	/* ARM instructions require word alignment; Thumb instructions only
	 * require halfword alignment.  The saved SPSR records the state in
	 * which the interrupted user code was executing. */
	if (f[14] & ((f[0] & (1u << 5)) ? 1u : 3u))
		return 0;

	return 1;
}

uint32_t	allocate_pid()
{
	return current_pid++;
}

void		process_list(void)
{
	t_process	*curr = scheduled_processes;
	log("Process List:\n", 0);
	while (curr)
	{
		log("  %s [%-7lu] %-15s [state:0x%x, irq sp:0x%x, priority=%lu]\n", 0, curr->mode?"U":"K", curr->pid, curr->proc_name, curr->state, curr->irq_sp, curr->priority);
		//process_dump_regs(curr);
		//log("\n", 0);
		
		curr = curr->next;
	}
}

t_process *process_create(void (*entry)(void), char *name, int kernel_mode)
{
	t_process *p = calloc(sizeof(t_process), 1);
	if (!p)
	{
		log("PROC: Could not allocate new process\n", LOG_ERROR);
		return 0;
	}
	if (current_pid == (uint32_t)-1)
	{
		log("PROC: Maximum PID reached, kill some processes!\n", LOG_ERROR);
		kfree(p);
		return 0;
	}

	strlcpy(p->proc_name, name, 64);
	p->pid = allocate_pid();
	if (current_process && current_process->terminal_exec)
		p->parent_pid = current_process->pid;
	p->state = PROC_READY;
	p->kernel_stack = alloc_pages(KERNEL_STACK_PAGES);
	if (!p->kernel_stack)
	{
		kfree(p);
		return 0;
	}

	if (kernel_mode)
		p->mode = PROCESS_KERNEL;
	else
	{
		p->mode = PROCESS_USER;
		p->user_stack = alloc_pages(USER_STACK_PAGES);
		if (!p->user_stack)
		{
			free_pages(p->kernel_stack, KERNEL_STACK_PAGES);
			kfree(p);
			return 0;
		}
		p->user_sp = ((uint32_t)p->user_stack + USER_STACK_PAGES * PAGE_SIZE) & ~7;
	}

	for (int i = 0; i < FS_MAX_FDS; i++)
		p->fds[i] = (fs_fd){0};

	// prepare events fifo
	fifo_init(&p->events);

	prepare_initial_stack(p, entry);
	if (kernel_mode)
		p->user_sp = p->irq_sp;

	scheduler_add(p);
	return p;
}

t_process	*thread_create_current(void (*entry)(void), void (*trampoline)(void))
{
	t_process *owner = current_process;
	t_process *thread;
	uint32_t *frame;
	if (!owner || owner->mode != PROCESS_USER || !entry || !trampoline || current_pid == (uint32_t)-1)
		return 0;

	thread = calloc(sizeof(t_process), 1);
	if (!thread)
		return 0;

	thread->kernel_stack = alloc_pages(KERNEL_STACK_PAGES);
	thread->user_stack = alloc_pages(USER_STACK_PAGES);
	if (!thread->kernel_stack || !thread->user_stack)
		goto fail;

	thread->pid = allocate_pid();
	thread->state = PROC_READY;
	thread->mode = PROCESS_USER;
	thread->thread_owner_pid = owner->is_thread?owner->thread_owner_pid:owner->pid;
	thread->is_thread = 1;
	thread->address_space = owner->address_space;
	thread->image_vaddr_base = owner->image_vaddr_base;
	thread->image_size = owner->image_size;
	thread->image_backing = owner->image_backing;
	thread->heap_start = owner->heap_start;
	thread->heap_end = owner->heap_end;
	thread->user_sp = ((uint32_t)thread->user_stack + USER_STACK_PAGES * PAGE_SIZE) & ~7U;
	strlcpy(thread->proc_name, "USER THREAD", sizeof(thread->proc_name));
	for (int i = 0; i < FS_MAX_FDS; ++i)
		thread->fds[i] = owner->fds[i];

	fifo_init(&thread->events);
	prepare_initial_stack(thread, (void (*)(void))(uintptr_t)trampoline);

	frame = (uint32_t *)thread->irq_sp;
	frame[1] = (uint32_t)(uintptr_t)entry;
	if (mmu_map_user_range(&thread->address_space, thread->user_stack, USER_STACK_PAGES * PAGE_SIZE, 1, 0) ||
		mmu_map_kernel_range(&thread->address_space, thread->kernel_stack, KERNEL_STACK_PAGES * PAGE_SIZE))
	{
		mmu_unmap_range(&thread->address_space, thread->user_stack, USER_STACK_PAGES * PAGE_SIZE);
		mmu_unmap_range(&thread->address_space, thread->kernel_stack, KERNEL_STACK_PAGES * PAGE_SIZE);
		goto fail;
	}
	scheduler_add(thread);
	return thread;

fail:
	if (thread->user_stack)
		free_pages(thread->user_stack, USER_STACK_PAGES);
	if (thread->kernel_stack)
		free_pages(thread->kernel_stack, KERNEL_STACK_PAGES);
	kfree(thread);
	return 0;
}

int thread_destroy_current(uint32_t thread_pid)
{
	t_process *thread = scheduled_processes;
	uint32_t owner_pid;
	if (!current_process)
		return -1;
	owner_pid = current_process->is_thread ? current_process->thread_owner_pid : current_process->pid;
	while (thread && (thread->pid != thread_pid || !thread->is_thread || thread->thread_owner_pid != owner_pid))
		thread = thread->next;
	if (!thread || (thread->state != PROC_ZOMBIE && thread->state != PROC_CRASHED))
		return -1;
	scheduler_remove(thread);
	mmu_unmap_range(&thread->address_space, thread->user_stack, USER_STACK_PAGES * PAGE_SIZE);
	mmu_unmap_range(&thread->address_space, thread->kernel_stack, KERNEL_STACK_PAGES * PAGE_SIZE);
	free_pages(thread->user_stack, USER_STACK_PAGES);
	free_pages(thread->kernel_stack, KERNEL_STACK_PAGES);
	kfree(thread);
	return 0;
}

void thread_exit_current(void)
{
	t_process *exiting = current_process;
	t_process *next;
	if (!exiting || !exiting->is_thread)
		process_exit_current((uint32_t)-1);
	if (exiting->state == PROC_RUNNING)
		exiting->state = PROC_ZOMBIE;
	next = scheduler_next();
	if (!next)
	{
		current_process = 0;
		while (1)
			__asm__ volatile("wfe");
	}
	next->state = PROC_RUNNING;
	next->time_slice = TIME_SLICE_MS;
	current_process = next;
	mmu_switch_current();
	start_first_process(next);
}

void 	process_exit_current(uint32_t status_code)
{
	uint32_t	cpsr;
	t_process   *exiting;
	t_process   *next;

	cpsr = disable_interrupts();
	exiting = current_process;
	if (!exiting)
	{
		restore_interrupts(cpsr);
		return;
	}

	if (status_code >= (uint32_t)-7)
	{
		uint32_t exception_id = status_code == (uint32_t)-7 ? 0 : (uint32_t)-status_code;
		log("Crashed '%s' due to a %s\n", LOG_ERROR, exiting->proc_name, get_exception_name(exception_id));
		exiting->state = PROC_CRASHED;
	}
	else
	{
		log("Exited '%s' with status code: %lu\n", LOG_WARNING, exiting->proc_name, status_code);
		exiting->state = PROC_ZOMBIE;
	}
	if (exiting->parent_pid)
	{
		for (t_process *parent = scheduled_processes; parent; parent = parent->next)
		{
			if (parent->pid != exiting->parent_pid)
				continue;
			
			event_t event = {.type=EVENT_TERMINAL_EXIT, .timestamp=0, .x=0, .y=0, .key=(int32_t)exiting->state, .modifiers=0};
			fifo_push(&parent->events, &event);
			break;
		}
	}
	for (t_process *child = scheduled_processes; child; child = child->next)
		if (child->parent_pid == exiting->pid)
			child->parent_pid = 0;
	uint32_t owner_pid = exiting->is_thread ? exiting->thread_owner_pid : exiting->pid;
	t_process *child = scheduled_processes;
	while (child)
	{
		t_process *following = child->next;
		if (child != exiting && child->is_thread && child->thread_owner_pid == owner_pid)
		{
			scheduler_remove(child);
			process_retire(child);
		}
		child = following;
	}

	for (int i = 0; i < FS_MAX_FDS; i++)
	{
		if (exiting->fds[i].file.first_cluster)
			fat32_close(&exiting->fds[i].file);
	}
	for (int i = 0; i < 3; i++)
	{
		if (exiting->stdio_redirected[i] && exiting->stdio_fds[i].file.first_cluster)
			fat32_close(&exiting->stdio_fds[i].file);
	}

	scheduler_remove(exiting);
	process_retire(exiting);

	next = scheduler_next();
	if (!next)
	{
		current_process = 0;
		log("SCHEDULER: No other process to resume\n", LOG_WARNING);
		restore_interrupts(cpsr & ~(1u << 7));
		while (1)
			__asm__ volatile("wfe");
	}

	next->state = PROC_RUNNING;
	next->time_slice = TIME_SLICE_MS;
	current_process = next;

	mmu_switch_current();
	start_first_process(next);
}
