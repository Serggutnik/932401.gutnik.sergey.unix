#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/workqueue.h>
#include <linux/slab.h>
#include <linux/mutex.h>
#include <linux/random.h>
#include <linux/delay.h>
#include <linux/proc_fs.h>
#include <linux/seq_file.h>
#include <linux/uaccess.h>
#include <linux/string.h>

#define MAX_JOBS 128
#define MAX_ACTIVE 2
#define INITIAL_MIN 3
#define INITIAL_MAX 5

struct tsu_job {
    struct work_struct work;
    unsigned int id;
    unsigned int stages;
    unsigned int delay_ms;
    unsigned int current_stage;
    unsigned int completed_stages;
    unsigned int state;
};

enum {
    JOB_QUEUED,
    JOB_RUNNING,
    JOB_DONE,
    JOB_CANCELLED
};

static struct workqueue_struct *tsu_wq;
static struct proc_dir_entry *tsu_proc;
static struct tsu_job *jobs;
static unsigned int jobs_created;
static unsigned int next_id = 1;
static DEFINE_MUTEX(jobs_lock);

static const char *job_state(unsigned int state)
{
    switch (state) {
    case JOB_QUEUED:
        return "queued";
    case JOB_RUNNING:
        return "running";
    case JOB_DONE:
        return "done";
    case JOB_CANCELLED:
        return "cancelled";
    default:
        return "unknown";
    }
}

static void tsu_work(struct work_struct *work)
{
    struct tsu_job *job = container_of(work, struct tsu_job, work);
    unsigned int i;

    mutex_lock(&jobs_lock);
    job->state = JOB_RUNNING;
    mutex_unlock(&jobs_lock);

    for (i = 1; i <= job->stages; i++) {
        mutex_lock(&jobs_lock);
        job->current_stage = i;
        mutex_unlock(&jobs_lock);

        pr_info("tsulab: job %u stage %u/%u\n", job->id, i, job->stages);
        msleep(job->delay_ms);

        mutex_lock(&jobs_lock);
        job->completed_stages = i;
        mutex_unlock(&jobs_lock);
    }

    mutex_lock(&jobs_lock);
    job->state = JOB_DONE;
    mutex_unlock(&jobs_lock);

    pr_info("tsulab: job %u finished\n", job->id);
}

static int queue_job(void)
{
    struct tsu_job *job;
    unsigned int index;

    mutex_lock(&jobs_lock);

    if (jobs_created >= MAX_JOBS) {
        mutex_unlock(&jobs_lock);
        return -ENOSPC;
    }

    index = jobs_created;
    job = &jobs[index];
    job->id = next_id++;
    job->stages = 3 + get_random_u32() % 4;
    job->delay_ms = 1000 + get_random_u32() % 1000;
    job->current_stage = 0;
    job->completed_stages = 0;
    job->state = JOB_QUEUED;
    INIT_WORK(&job->work, tsu_work);
    jobs_created++;

    if (!queue_work(tsu_wq, &job->work)) {
        jobs_created--;
        mutex_unlock(&jobs_lock);
        return -EBUSY;
    }

    pr_info("tsulab: job %u queued, stages=%u, delay=%u ms\n",
            job->id, job->stages, job->delay_ms);

    mutex_unlock(&jobs_lock);
    return 0;
}

static int tsu_show(struct seq_file *m, void *v)
{
    unsigned int i;

    mutex_lock(&jobs_lock);
    seq_puts(m, "id state stage completed total delay_ms\n");

    for (i = 0; i < jobs_created; i++) {
        seq_printf(m, "%u %s %u %u %u %u\n",
                   jobs[i].id,
                   job_state(jobs[i].state),
                   jobs[i].current_stage,
                   jobs[i].completed_stages,
                   jobs[i].stages,
                   jobs[i].delay_ms);
    }

    mutex_unlock(&jobs_lock);
    return 0;
}

static int tsu_open(struct inode *inode, struct file *file)
{
    return single_open(file, tsu_show, NULL);
}

static ssize_t tsu_write(struct file *file, const char __user *buffer,
                         size_t count, loff_t *position)
{
    char command[32];
    int result;

    if (!count || count >= sizeof(command))
        return -EINVAL;

    if (copy_from_user(command, buffer, count))
        return -EFAULT;

    command[count] = '\0';
    strim(command);

    if (strcmp(command, "start"))
        return -EINVAL;

    result = queue_job();
    if (result)
        return result;

    return count;
}

static const struct proc_ops tsu_proc_ops = {
    .proc_open = tsu_open,
    .proc_read = seq_read,
    .proc_lseek = seq_lseek,
    .proc_release = single_release,
    .proc_write = tsu_write,
};

static int __init tsulab_init(void)
{
    unsigned int i;
    unsigned int initial_jobs;
    int result;

    jobs = kcalloc(MAX_JOBS, sizeof(*jobs), GFP_KERNEL);
    if (!jobs)
        return -ENOMEM;

    tsu_wq = alloc_workqueue("tsulab_wq", WQ_UNBOUND, MAX_ACTIVE);
    if (!tsu_wq) {
        kfree(jobs);
        return -ENOMEM;
    }

    tsu_proc = proc_create("tsulab", 0644, NULL, &tsu_proc_ops);
    if (!tsu_proc) {
        destroy_workqueue(tsu_wq);
        kfree(jobs);
        return -ENOMEM;
    }

    initial_jobs = INITIAL_MIN + get_random_u32() % (INITIAL_MAX - INITIAL_MIN + 1);

    for (i = 0; i < initial_jobs; i++) {
        result = queue_job();
        if (result)
            break;
    }

    mutex_lock(&jobs_lock);
    i = jobs_created;
    mutex_unlock(&jobs_lock);

    pr_info("tsulab: module loaded, initial jobs=%u, max active=%u\n",
            i, MAX_ACTIVE);
    return 0;
}

static void __exit tsulab_exit(void)
{
    unsigned int i;

    proc_remove(tsu_proc);

    for (i = 0; i < jobs_created; i++) {
        if (cancel_work_sync(&jobs[i].work)) {
            jobs[i].state = JOB_CANCELLED;
            pr_info("tsulab: job %u cancelled at stage %u/%u\n",
                    jobs[i].id, jobs[i].completed_stages, jobs[i].stages);
        } else {
            pr_info("tsulab: job %u completed\n", jobs[i].id);
        }
    }

    destroy_workqueue(tsu_wq);
    kfree(jobs);
    pr_info("tsulab: all jobs completed or cancelled, module unloaded\n");
}

module_init(tsulab_init);
module_exit(tsulab_exit);

MODULE_LICENSE("GPL");
MODULE_AUTHOR("PicoVim");
MODULE_DESCRIPTION("Long-running workqueue tasks with proc control");
