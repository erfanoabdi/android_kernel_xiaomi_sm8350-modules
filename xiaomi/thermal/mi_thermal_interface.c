#include <linux/cpu_cooling.h>
#include <linux/cpufreq.h>
#include <linux/device.h>
#include <linux/err.h>
#include <linux/idr.h>
#include <linux/kdev_t.h>
#include <linux/module.h>
#include <linux/of.h>
#include <linux/pm_qos.h>
#include <linux/reboot.h>
#include <linux/slab.h>
#include <linux/string.h>
#include <linux/suspend.h>
#include <linux/thermal.h>
#include <drm/mi_disp_notifier.h>
#include <net/netlink.h>
#include <net/genetlink.h>
#include <linux/power_supply.h>
#include <linux/workqueue.h>

struct mi_thermal_device  {
	struct device *dev;
	struct class *class;
	struct attribute_group attrs;
	struct notifier_block psy_nb;
	struct work_struct usb_online_work;
	int usb_online;
};

static struct mi_thermal_device mi_thermal_dev;

struct screen_monitor {
	struct notifier_block thermal_notifier;
	int screen_state;
};
struct screen_monitor sm;

static ssize_t thermal_screen_state_show(struct device *dev,
		struct device_attribute *attr, char *buf)
{
	return snprintf(buf, PAGE_SIZE, "%d\n", sm.screen_state);
}

static DEVICE_ATTR(screen_state, 0664,
		thermal_screen_state_show, NULL);

static ssize_t thermal_usb_online_show(struct device *dev,
		struct device_attribute *attr, char *buf)
{
	return snprintf(buf, PAGE_SIZE, "%d\n", mi_thermal_dev.usb_online);
}

static DEVICE_ATTR(usb_online, 0664,
		thermal_usb_online_show, NULL);

static struct attribute *mi_thermal_dev_attr_group[] = {
	&dev_attr_screen_state.attr,
	&dev_attr_usb_online.attr,
	NULL,
};

static const char *get_screen_state_name(int mode)
{
	switch (mode) {
	case MI_DISP_DPMS_ON:
		return "On";
	case MI_DISP_DPMS_LP1:
		return "Doze";
	case MI_DISP_DPMS_LP2:
		return "DozeSuspend";
	case MI_DISP_DPMS_POWERDOWN:
		return "Off";
	default:
		return "Unknown";
	}
}

static int screen_state_for_thermal_callback(struct notifier_block *nb,
		unsigned long val, void *data)
{
	struct mi_disp_notifier *evdata = data;
	unsigned int blank;

	if (val != MI_DISP_DPMS_EVENT || !evdata || !evdata->data)
		return 0;

	blank = *(int *)(evdata->data);
	switch (blank) {
	case MI_DISP_DPMS_ON:
		sm.screen_state = 1;
		break;
	case MI_DISP_DPMS_LP1:
	case MI_DISP_DPMS_LP2:
	case MI_DISP_DPMS_POWERDOWN:
		sm.screen_state = 0;
		break;
	default:
		break;
	}

	pr_warn("%s: %s, sm.screen_state = %d\n", __func__, get_screen_state_name(blank),
			sm.screen_state);
	sysfs_notify(&mi_thermal_dev.dev->kobj, NULL, "screen_state");

	return NOTIFY_OK;
}

static void usb_online_work_fn(struct work_struct *work)
{
	static struct power_supply *usb_psy;
	union power_supply_propval ret = {0,};
	int err;

	if (!usb_psy)
		usb_psy = power_supply_get_by_name("usb");
	if (!usb_psy)
		return;

	err = power_supply_get_property(usb_psy, POWER_SUPPLY_PROP_ONLINE, &ret);
	if (err) {
		pr_err("usb online read error:%d\n", err);
		return;
	}
	mi_thermal_dev.usb_online = ret.intval;
	if (mi_thermal_dev.dev)
		sysfs_notify(&mi_thermal_dev.dev->kobj, NULL, "usb_online");
}

/*
 * power_supply notifiers run on an atomic chain (RCU read side), and reading
 * the usb ONLINE property sleeps in the battery charger glink path, so only
 * queue the read here.
 */
static int usb_online_callback(struct notifier_block *nb,
		unsigned long val, void *data)
{
	struct power_supply *psy = data;

	if (strcmp(psy->desc->name, "usb"))
		return NOTIFY_OK;

	schedule_work(&mi_thermal_dev.usb_online_work);

	return NOTIFY_OK;
}


/*
 * Xiaomi thermal_message device (/sys/class/thermal/thermal_message), as on
 * the msm-5.4 Xiaomi kernels: plain value holders that the Xiaomi thermal
 * HAL / mi_thermald read and write, plus cpu_limits.
 */
static struct device thermal_message_dev;

static const char *board_sensor;

#define THERMAL_MSG_INT_ATTR(_name, _mode, _init)				\
static atomic_t msg_##_name = ATOMIC_INIT(_init);				\
static ssize_t _name##_show(struct device *dev,				\
			    struct device_attribute *attr, char *buf)		\
{										\
	return scnprintf(buf, PAGE_SIZE, "%d\n", atomic_read(&msg_##_name));	\
}										\
static ssize_t _name##_store(struct device *dev,				\
			     struct device_attribute *attr,			\
			     const char *buf, size_t len)			\
{										\
	atomic_set(&msg_##_name, simple_strtol(buf, NULL, 10));		\
	return len;								\
}										\
static DEVICE_ATTR(_name, _mode, _name##_show, _name##_store)

#define THERMAL_MSG_STR_ATTR(_name, _mode)					\
static char msg_##_name[128];							\
static ssize_t _name##_show(struct device *dev,				\
			    struct device_attribute *attr, char *buf)		\
{										\
	return scnprintf(buf, PAGE_SIZE, "%s", msg_##_name);			\
}										\
static ssize_t _name##_store(struct device *dev,				\
			     struct device_attribute *attr,			\
			     const char *buf, size_t len)			\
{										\
	scnprintf(msg_##_name, sizeof(msg_##_name), "%s", buf);		\
	return len;								\
}										\
static DEVICE_ATTR(_name, _mode, _name##_show, _name##_store)

THERMAL_MSG_INT_ATTR(sconfig, 0664, -1);
THERMAL_MSG_INT_ATTR(balance_mode, 0664, 0);
THERMAL_MSG_INT_ATTR(temp_state, 0664, 0);
THERMAL_MSG_INT_ATTR(charger_temp, 0664, -1);
THERMAL_MSG_INT_ATTR(modem_limit, 0664, 0);
THERMAL_MSG_INT_ATTR(market_download_limit, 0664, 0);
THERMAL_MSG_INT_ATTR(flash_state, 0664, 0);
THERMAL_MSG_INT_ATTR(wifi_limit, 0664, 0);
THERMAL_MSG_INT_ATTR(poor_modem_limit, 0664, 0);
THERMAL_MSG_STR_ATTR(boost, 0644);
THERMAL_MSG_STR_ATTR(board_sensor_temp, 0664);
THERMAL_MSG_STR_ATTR(board_sensor_second_temp, 0664);

/* cpu_limits: cap a cluster with a freq_qos max request (replaces the core cpufreq_cooling hook) */
static struct freq_qos_request mi_cpu_qos[NR_CPUS];
static bool mi_cpu_qos_valid[NR_CPUS];
static void mi_cpu_limits_set(unsigned int cpu, unsigned int max_khz)
{
	struct cpufreq_policy *pol;
	int ret;

	if (cpu >= nr_cpu_ids)
		return;
	pol = cpufreq_cpu_get(cpu);
	if (!pol)
		return;
	cpu = pol->cpu;
	if (!mi_cpu_qos_valid[cpu]) {
		ret = freq_qos_add_request(&pol->constraints, &mi_cpu_qos[cpu], FREQ_QOS_MAX, max_khz);
		mi_cpu_qos_valid[cpu] = ret >= 0;
	} else {
		freq_qos_update_request(&mi_cpu_qos[cpu], max_khz);
	}
	cpufreq_cpu_put(pol);
}


static ssize_t cpu_limits_show(struct device *dev,
			       struct device_attribute *attr, char *buf)
{
	return 0;
}

static ssize_t cpu_limits_store(struct device *dev,
				struct device_attribute *attr,
				const char *buf, size_t len)
{
	unsigned int cpu, max;

	if (sscanf(buf, "cpu%u %u", &cpu, &max) != 2) {
		pr_err("input param error, can not prase param\n");
		return -EINVAL;
	}

	mi_cpu_limits_set(cpu, max);

	return len;
}
static DEVICE_ATTR(cpu_limits, 0664, cpu_limits_show, cpu_limits_store);

static ssize_t board_sensor_show(struct device *dev,
				 struct device_attribute *attr, char *buf)
{
	return scnprintf(buf, PAGE_SIZE, "%s",
			 board_sensor ? board_sensor : "invalid");
}
static DEVICE_ATTR(board_sensor, 0664, board_sensor_show, NULL);

static struct attribute *thermal_message_attrs[] = {
	&dev_attr_sconfig.attr,
	&dev_attr_balance_mode.attr,
	&dev_attr_boost.attr,
	&dev_attr_temp_state.attr,
	&dev_attr_cpu_limits.attr,
	&dev_attr_board_sensor.attr,
	&dev_attr_board_sensor_temp.attr,
	&dev_attr_board_sensor_second_temp.attr,
	&dev_attr_charger_temp.attr,
	&dev_attr_modem_limit.attr,
	&dev_attr_market_download_limit.attr,
	&dev_attr_flash_state.attr,
	&dev_attr_wifi_limit.attr,
	&dev_attr_poor_modem_limit.attr,
	NULL,
};
ATTRIBUTE_GROUPS(thermal_message);

/* /sys/class/thermal/ is owned by the (built-in) thermal core; borrow its class from any registered zone */
static struct class *mi_find_thermal_class(void)
{
	struct device_node *tzs = of_find_node_by_name(NULL, "thermal-zones"), *c;
	struct thermal_zone_device *tz;
	struct class *cls = NULL;

	for_each_child_of_node(tzs, c) {
		tz = thermal_zone_get_zone_by_name(c->name);
		if (!IS_ERR_OR_NULL(tz)) { cls = tz->device.class; of_node_put(c); break; }
	}
	of_node_put(tzs);
	return cls;
}

static int create_thermal_message_node(void)
{
	int ret;
	struct device_node *np = of_find_node_by_name(NULL, "thermal-message");

	if (!np || of_property_read_string(np, "board-sensor", &board_sensor))
		pr_warn("Thermal: Can not parse thermal message node\n");
	of_node_put(np);

	thermal_message_dev.class = mi_find_thermal_class();
	if (!thermal_message_dev.class)
		return -EPROBE_DEFER;
	thermal_message_dev.groups = thermal_message_groups;
	dev_set_name(&thermal_message_dev, "thermal_message");
	ret = device_register(&thermal_message_dev);
	if (ret) {
		put_device(&thermal_message_dev);
		return ret;
	}
	mi_thermal_dev.class = thermal_message_dev.class;
	mi_thermal_dev.dev = &thermal_message_dev;
	mi_thermal_dev.attrs.attrs = mi_thermal_dev_attr_group;
	ret = sysfs_create_group(&mi_thermal_dev.dev->kobj, &mi_thermal_dev.attrs);
	if (ret) {
		device_unregister(&thermal_message_dev);
		pr_err("%s ERROR: Cannot create sysfs structure!:%d\n", __func__, ret);
		return -ENODEV;
	}
	return 0;
}

static void destroy_thermal_message_node(void)
{
	sysfs_remove_group(&mi_thermal_dev.dev->kobj, &mi_thermal_dev.attrs);
	device_unregister(&thermal_message_dev);
	mi_thermal_dev.class = NULL;
	mi_thermal_dev.dev = NULL;
	mi_thermal_dev.attrs.attrs = NULL;
}

static int __init mi_thermal_interface_init(void)
{
	int ret = 0;
	if (create_thermal_message_node()){
		pr_warn("Thermal: create screen state failed\n");
	}
	sm.thermal_notifier.notifier_call = screen_state_for_thermal_callback;
	if (mi_disp_register_client(&sm.thermal_notifier) < 0) {
		pr_warn("Thermal: register screen state callback failed\n");
	}
	INIT_WORK(&mi_thermal_dev.usb_online_work, usb_online_work_fn);
	mi_thermal_dev.psy_nb.notifier_call = usb_online_callback;
	ret = power_supply_reg_notifier(&mi_thermal_dev.psy_nb);
	if (ret < 0) {
		pr_err("usb online notifier registration error. defer. err:%d\n",
			ret);
		ret = -EPROBE_DEFER;
	}
	return 0;
}

static void __exit mi_thermal_interface_exit(void)
{
	power_supply_unreg_notifier(&mi_thermal_dev.psy_nb);
	cancel_work_sync(&mi_thermal_dev.usb_online_work);
	mi_disp_unregister_client(&sm.thermal_notifier);
	destroy_thermal_message_node();
}

module_init(mi_thermal_interface_init);
module_exit(mi_thermal_interface_exit);

MODULE_AUTHOR("Fankl");
MODULE_DESCRIPTION("Xiaomi thermal control interface");
MODULE_LICENSE("GPL v2");

