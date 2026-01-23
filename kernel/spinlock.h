// Mutual exclusion lock.
struct spinlock {
  uint locked;       // Is the lock held?

  // For debugging:
  char *name;        // Name of lock.
  struct cpu *cpu;   // The cpu holding the lock.
#ifdef LAB_LOCK
  int nts;
  int n;
#endif
};
void initlock(struct spinlock *lk, char *name);
void push_off(void);
void pop_off(void);
void
acquire(struct spinlock *lk);
void
release(struct spinlock *lk);