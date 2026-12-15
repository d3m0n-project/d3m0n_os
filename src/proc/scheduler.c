#include "proc/proc.h"
#include "proc/interrupts.h"
#include "d3m0n.h"
#include "proc/watchdog.h"

t_process				*scheduled_processes = 0;
t_process				*scheduled_processes_tail = 0;
t_process				*current_process = 0;

extern void	start_first_process(t_process *proc);

void	scheduler_add(t_process *p)
{
	if (!p)
		return;

	p->next = 0;
	p->time_slice = TIME_SLICE_MS;
	p->state = PROC_READY;
	if (!scheduled_processes)
	{
		scheduled_processes = p;
		scheduled_processes_tail = p;
		return;
	}

	scheduled_processes_tail->next = p;
	scheduled_processes_tail = p;
}

t_process	*scheduler_next(void)
{
	t_process	*start;
	t_process	*next;

	if (!scheduled_processes)
		return 0;

	start = (current_process && current_process->next)?current_process->next:scheduled_processes;
	next = start;
	do {
		if (next->state == PROC_READY)
			return next;
		next = next->next ? next->next : scheduled_processes;
	} while (next != start);

	return 0;
}


void	scheduler_remove(t_process *p)
{
	t_process *curr;

	if (!p || !scheduled_processes)
		return;

	if (p == current_process)
		current_process = 0;

	if (scheduled_processes == p)
	{
		scheduled_processes = p->next;
		p->next = 0;
		if (!scheduled_processes)
			scheduled_processes_tail = 0;
		return;
	}
	curr = scheduled_processes;
	while (curr->next)
	{
		if (curr->next == p)
		{
			curr->next = p->next;
			p->next = 0;
			if (scheduled_processes_tail == p)
				scheduled_processes_tail = curr;
			return;
		}
		curr = curr->next;
	}
}

void schedule(void)
{
	t_process	*old;
	t_process	*next;

	mmu_switch_table(mmu_kernel_table());
	old = current_process;
	next = scheduler_next();
	if (!next || next == old)
		return;

	if (old && old->state == PROC_RUNNING)
		old->state = PROC_READY;

	next->state = PROC_RUNNING;
	next->time_slice = TIME_SLICE_MS;
	current_process = next;
}

void	mmu_switch_current(void)
{
	if (current_process && current_process->mode == PROCESS_USER)
		mmu_switch_table(current_process->address_space.l1);
	else
		mmu_switch_table(mmu_kernel_table());
}



void scheduler_start()
{
	current_process = scheduler_next();
	if (!current_process)
	{
		panic("SCHEDULER: No init process!\n");
		return;
	}

	current_process->state = PROC_RUNNING;
	mmu_switch_current();

	// jump to first process
	start_first_process(current_process);
}

void timer_handler(void)
{
	timer_ack();
	watchdog_feed();
	process_reap_retired();
	if (!current_process)
		return;

	//if (!process_context_valid(current_process))
	//	log("proc '%s' has an invalid context\n", LOG_WARNING, current_process->proc_name);

	check_stack_canary(current_process);
	if (current_process->time_slice > 0)
		current_process->time_slice--;
	
	if (current_process->time_slice == 0)
	{
		current_process->time_slice = TIME_SLICE_MS;
		schedule();
	}
}

void irq_dispatch(void)
{
	#if D3M0N_QEMU_VIRTIO_GPU
	volatile uint32_t *gicc = (volatile uint32_t *)(uintptr_t)0x08010000u;
	uint32_t iar = gicc[0x00C / 4];
	uint32_t irq = iar & 0x3FFu;
	if (irq == 30u)
		timer_handler();
	if (irq < 1020u)
		gicc[0x010 / 4] = iar;
	return;
	#endif
	#if !D3M0N_QEMU
	uint32_t iar = GICC_IAR;
	uint32_t irq = iar & 0x3FFu;
	if (irq == H616_TIMER_IRQ)
		timer_handler();
	GICC_EOIR = iar;
	return;
	#endif
	uint32_t pending = IRQ_PENDING_1;
	if (pending & (1 << 1))
	{
		ST_CS = (1 << 1);
		timer_handler();
	}
}
