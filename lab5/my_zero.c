#include <linux/module.h>
#include <linux/fs.h>
#include <linux/miscdevice.h>
#include <linux/uaccess.h>

static ssize_t my_zero_read(struct file *file, char __user *buf, size_t count, loff_t *ppos)
{
    if (clear_user(buf, count))
        return -EFAULT;

    return count;
}

static const struct file_operations my_zero_fops = {
    .owner = THIS_MODULE,
    .read = my_zero_read,
};

static struct miscdevice my_zero_device = {
    .minor = MISC_DYNAMIC_MINOR,
    .name = "my_zero",
    .fops = &my_zero_fops,
    .mode = 0444,
};

static int __init my_zero_init(void)
{
    int ret;

    ret = misc_register(&my_zero_device);
    if (ret)
        return ret;

    pr_info("my_zero: device registered\n");
    return 0;
}

static void __exit my_zero_exit(void)
{
    misc_deregister(&my_zero_device);
    pr_info("my_zero: device removed\n");
}

module_init(my_zero_init);
module_exit(my_zero_exit);

MODULE_LICENSE("GPL");
MODULE_AUTHOR("PicoVim");
MODULE_DESCRIPTION("Simple /dev/zero emulator");
