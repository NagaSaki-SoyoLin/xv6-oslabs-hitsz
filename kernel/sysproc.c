#include "types.h"
#include "riscv.h"
#include "defs.h"
#include "date.h"
#include "param.h"
#include "memlayout.h"
#include "spinlock.h"
#include "proc.h"

extern struct proc proc[NPROC];  // 全局进程表, 定义在 kernel/proc.c

uint64
sys_exit(void)
{
  int n;
  if(argint(0, &n) < 0)
    return -1;
  exit(n);
  return 0;  // not reached
}

uint64
sys_getpid(void)
{
  return myproc()->pid;
}

uint64
sys_fork(void)
{
  return fork();
}

uint64
sys_wait(void)
{
  uint64 p;
  int flags;  // 第二个参数: 非阻塞选项
  if(argaddr(0, &p) < 0)
    return -1;
  if(argint(1, &flags) < 0)
    return -1;
  return wait(p, flags);
}

uint64
sys_sbrk(void)
{
  int addr;
  int n;

  if(argint(0, &n) < 0)
    return -1;
  addr = myproc()->sz;
  if(growproc(n) < 0)
    return -1;
  return addr;
}

uint64
sys_sleep(void)
{
  int n;
  uint ticks0;

  if(argint(0, &n) < 0)
    return -1;
  acquire(&tickslock);
  ticks0 = ticks;
  while(ticks - ticks0 < n){
    if(myproc()->killed){
      release(&tickslock);
      return -1;
    }
    sleep(&ticks, &tickslock);
  }
  release(&tickslock);
  return 0;
}

uint64
sys_kill(void)
{
  int pid;

  if(argint(0, &pid) < 0)
    return -1;
  return kill(pid);
}

// return how many clock tick interrupts have occurred
// since start.
uint64
sys_uptime(void)
{
  uint xticks;

  acquire(&tickslock);
  xticks = ticks;
  release(&tickslock);
  return xticks;
}

// rename 系统调用: 修改当前进程的名字, 便于调试输出
uint64
sys_rename(void)
{
  char name[16];
  int len = argstr(0, name, MAXPATH);
  if(len < 0)
    return -1;
  struct proc *p = myproc();
  memmove(p->name, name, len);
  p->name[len] = '\0';
  return 0;
}

// yield 系统调用: 打印当前进程上下文信息并让出 CPU
uint64
sys_yield(void)
{
  struct proc *p = myproc();

  acquire(&p->lock);
  printf("Save the context of the process to the memory region from address %p to %p\n",
         &p->context, &p->context + 1);
  printf("Current running process pid is %d and user pc is %p\n",
         p->pid, p->trapframe->epc);
  release(&p->lock);

  for(int i = 0; i < NPROC; i++){
    struct proc *pn = &proc[(p - proc + i + 1) % NPROC];
    acquire(&pn->lock);
    if(pn->state == RUNNABLE){
      printf("Next runnable process pid is %d and user pc is %p\n",
             pn->pid, pn->trapframe->epc);
      release(&pn->lock);
      break;
    }
    release(&pn->lock);
  }

  yield();
  return 0;
}

// seccomp_ctl: op==0 设置系统调用白名单位掩码, op==1 设置最大子进程数
uint64
sys_seccomp_ctl(void)
{
  int op;
  uint64 arg;
  if(argint(0, &op) < 0)
    return -1;
  if(argaddr(1, &arg) < 0)
    return -1;

  struct proc *p = myproc();
  if(op == 0){
    p->seccomp_mask = arg;
    return 0;
  }
  if(op == 1){
    p->maxchcnt = arg;
    return 0;
  }
  return -1;
}

// seccomp_getlog: 把审计日志写入用户缓冲区, 并把实际条数写回 len
uint64
sys_seccomp_getlog(void)
{
  uint64 buf_addr, len_addr;
  if(argaddr(0, &buf_addr) < 0)
    return -1;
  if(argaddr(1, &len_addr) < 0)
    return -1;

  struct proc *p = myproc();
  int len;
  int n;

  if(copyin(p->pagetable, (char *)&len, len_addr, sizeof(len)) < 0)
    return -1;
  n = p->auditlog_pos < len ? p->auditlog_pos : len;
  if(n > 0 && copyout(p->pagetable, buf_addr, (char *)p->auditlog, n * sizeof(uint64)) < 0)
    return -1;
  if(copyout(p->pagetable, len_addr, (char *)&n, sizeof(n)) < 0)
    return -1;

  return 0;
}
