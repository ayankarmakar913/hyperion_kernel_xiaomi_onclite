/*
 * KCAL display color control sysfs driver for Qualcomm MDSS (onclite / SDM632)
 * Exposes standard /sys/devices/platform/kcal_ctrl.0/* interface.
 */

#include <linux/kernel.h>
#include <linux/module.h>
#include <linux/platform_device.h>
#include <linux/init.h>

extern int mdss_mdp_pp_kcal_update(int enable, int red, int green, int blue,
				   int invert, int sat, int val, int cont,
				   int hue);

struct kcal_lut_data {
	int red;
	int green;
	int blue;
	int minimum;
	int enable;
	int invert;
	int sat;
	int hue;
	int val;
	int cont;
};

static struct kcal_lut_data kcal_data = {
	.red = 256,
	.green = 256,
	.blue = 256,
	.minimum = 35,
	.enable = 0,
	.invert = 0,
	.sat = 255,
	.hue = 0,
	.val = 255,
	.cont = 255,
};

static void kcal_apply(void)
{
	mdss_mdp_pp_kcal_update(kcal_data.enable,
				kcal_data.red, kcal_data.green, kcal_data.blue,
				kcal_data.invert, kcal_data.sat, kcal_data.val,
				kcal_data.cont, kcal_data.hue);
}

static ssize_t kcal_store(struct device *dev, struct device_attribute *attr,
			  const char *buf, size_t count)
{
	int r, g, b;

	if (sscanf(buf, "%d %d %d", &r, &g, &b) != 3)
		return -EINVAL;

	if (r < 0 || r > 256 || g < 0 || g > 256 || b < 0 || b > 256)
		return -EINVAL;

	kcal_data.red = max(r, kcal_data.minimum);
	kcal_data.green = max(g, kcal_data.minimum);
	kcal_data.blue = max(b, kcal_data.minimum);
	kcal_apply();
	return count;
}

static ssize_t kcal_show(struct device *dev, struct device_attribute *attr,
			 char *buf)
{
	return scnprintf(buf, PAGE_SIZE, "%d %d %d\n",
			 kcal_data.red, kcal_data.green, kcal_data.blue);
}

static ssize_t kcal_min_store(struct device *dev, struct device_attribute *attr,
			      const char *buf, size_t count)
{
	int v;

	if (kstrtoint(buf, 10, &v) || v < 0 || v > 256)
		return -EINVAL;
	kcal_data.minimum = v;
	kcal_apply();
	return count;
}

static ssize_t kcal_min_show(struct device *dev, struct device_attribute *attr,
			     char *buf)
{
	return scnprintf(buf, PAGE_SIZE, "%d\n", kcal_data.minimum);
}

static ssize_t kcal_enable_store(struct device *dev,
				 struct device_attribute *attr,
				 const char *buf, size_t count)
{
	int v;

	if (kstrtoint(buf, 10, &v) || (v != 0 && v != 1))
		return -EINVAL;
	kcal_data.enable = v;
	kcal_apply();
	return count;
}

static ssize_t kcal_enable_show(struct device *dev,
				struct device_attribute *attr, char *buf)
{
	return scnprintf(buf, PAGE_SIZE, "%d\n", kcal_data.enable);
}

static ssize_t kcal_invert_store(struct device *dev,
				 struct device_attribute *attr,
				 const char *buf, size_t count)
{
	int v;

	if (kstrtoint(buf, 10, &v) || (v != 0 && v != 1))
		return -EINVAL;
	kcal_data.invert = v;
	kcal_apply();
	return count;
}

static ssize_t kcal_invert_show(struct device *dev,
				struct device_attribute *attr, char *buf)
{
	return scnprintf(buf, PAGE_SIZE, "%d\n", kcal_data.invert);
}

static ssize_t kcal_sat_store(struct device *dev, struct device_attribute *attr,
			      const char *buf, size_t count)
{
	int v;

	if (kstrtoint(buf, 10, &v) || (v != 128 && (v < 224 || v > 383)))
		return -EINVAL;
	kcal_data.sat = v;
	kcal_apply();
	return count;
}

static ssize_t kcal_sat_show(struct device *dev, struct device_attribute *attr,
			     char *buf)
{
	return scnprintf(buf, PAGE_SIZE, "%d\n", kcal_data.sat);
}

static ssize_t kcal_hue_store(struct device *dev, struct device_attribute *attr,
			      const char *buf, size_t count)
{
	int v;

	if (kstrtoint(buf, 10, &v) || v < 0 || v > 1536)
		return -EINVAL;
	kcal_data.hue = v;
	kcal_apply();
	return count;
}

static ssize_t kcal_hue_show(struct device *dev, struct device_attribute *attr,
			     char *buf)
{
	return scnprintf(buf, PAGE_SIZE, "%d\n", kcal_data.hue);
}

static ssize_t kcal_val_store(struct device *dev, struct device_attribute *attr,
			      const char *buf, size_t count)
{
	int v;

	if (kstrtoint(buf, 10, &v) || v < 128 || v > 383)
		return -EINVAL;
	kcal_data.val = v;
	kcal_apply();
	return count;
}

static ssize_t kcal_val_show(struct device *dev, struct device_attribute *attr,
			     char *buf)
{
	return scnprintf(buf, PAGE_SIZE, "%d\n", kcal_data.val);
}

static ssize_t kcal_cont_store(struct device *dev,
			       struct device_attribute *attr,
			       const char *buf, size_t count)
{
	int v;

	if (kstrtoint(buf, 10, &v) || v < 128 || v > 383)
		return -EINVAL;
	kcal_data.cont = v;
	kcal_apply();
	return count;
}

static ssize_t kcal_cont_show(struct device *dev, struct device_attribute *attr,
			      char *buf)
{
	return scnprintf(buf, PAGE_SIZE, "%d\n", kcal_data.cont);
}

static DEVICE_ATTR(kcal, 0644, kcal_show, kcal_store);
static DEVICE_ATTR(kcal_min, 0644, kcal_min_show, kcal_min_store);
static DEVICE_ATTR(kcal_enable, 0644, kcal_enable_show, kcal_enable_store);
static DEVICE_ATTR(kcal_invert, 0644, kcal_invert_show, kcal_invert_store);
static DEVICE_ATTR(kcal_sat, 0644, kcal_sat_show, kcal_sat_store);
static DEVICE_ATTR(kcal_hue, 0644, kcal_hue_show, kcal_hue_store);
static DEVICE_ATTR(kcal_val, 0644, kcal_val_show, kcal_val_store);
static DEVICE_ATTR(kcal_cont, 0644, kcal_cont_show, kcal_cont_store);

static int kcal_ctrl_probe(struct platform_device *pdev)
{
	int ret = 0;

	ret |= device_create_file(&pdev->dev, &dev_attr_kcal);
	ret |= device_create_file(&pdev->dev, &dev_attr_kcal_min);
	ret |= device_create_file(&pdev->dev, &dev_attr_kcal_enable);
	ret |= device_create_file(&pdev->dev, &dev_attr_kcal_invert);
	ret |= device_create_file(&pdev->dev, &dev_attr_kcal_sat);
	ret |= device_create_file(&pdev->dev, &dev_attr_kcal_hue);
	ret |= device_create_file(&pdev->dev, &dev_attr_kcal_val);
	ret |= device_create_file(&pdev->dev, &dev_attr_kcal_cont);
	if (ret)
		pr_err("kcal_ctrl: failed creating sysfs files\n");
	else
		pr_info("kcal_ctrl: initialized\n");
	return ret;
}

static int kcal_ctrl_remove(struct platform_device *pdev)
{
	device_remove_file(&pdev->dev, &dev_attr_kcal);
	device_remove_file(&pdev->dev, &dev_attr_kcal_min);
	device_remove_file(&pdev->dev, &dev_attr_kcal_enable);
	device_remove_file(&pdev->dev, &dev_attr_kcal_invert);
	device_remove_file(&pdev->dev, &dev_attr_kcal_sat);
	device_remove_file(&pdev->dev, &dev_attr_kcal_hue);
	device_remove_file(&pdev->dev, &dev_attr_kcal_val);
	device_remove_file(&pdev->dev, &dev_attr_kcal_cont);
	return 0;
}

static struct platform_driver kcal_ctrl_driver = {
	.probe = kcal_ctrl_probe,
	.remove = kcal_ctrl_remove,
	.driver = {
		.name = "kcal_ctrl",
		.owner = THIS_MODULE,
	},
};

static struct platform_device kcal_ctrl_device = {
	.name = "kcal_ctrl",
	.id = 0,
};

static int __init kcal_ctrl_init(void)
{
	int ret = platform_driver_register(&kcal_ctrl_driver);

	if (ret)
		return ret;
	ret = platform_device_register(&kcal_ctrl_device);
	if (ret)
		platform_driver_unregister(&kcal_ctrl_driver);
	return ret;
}
late_initcall(kcal_ctrl_init);
