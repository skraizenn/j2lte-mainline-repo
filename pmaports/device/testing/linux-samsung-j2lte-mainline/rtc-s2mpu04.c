// SPDX-License-Identifier: GPL-2.0-only
/*
 * Minimal standalone RTC driver for Samsung S2MPU04 PMIC (Exynos 3475 / SM-J200F)
 *
 * The RTC register bank lives at 7-bit I2C address 0x06 on HSI2C2 (0x104c0000).
 */

#include <linux/delay.h>
#include <linux/i2c.h>
#include <linux/kernel.h>
#include <linux/module.h>
#include <linux/of.h>
#include <linux/rtc.h>

#define S2MPU04_RTC_CTRL	0x00
#define S2MPU04_RTC_UPDATE	0x02
#define S2MPU04_RTC_SEC		0x04

#define RTC_BCD_EN_MASK		BIT(0)
#define RTC_MODEL24_MASK	BIT(1)

#define RTC_RUDR_MASK		BIT(0)
#define RTC_WUDR_MASK_REV	BIT(1)

#define RTC_NR_TIME_REGS	7

enum {
	RTC_SEC = 0,
	RTC_MIN,
	RTC_HOUR,
	RTC_WEEKDAY,
	RTC_DATE,
	RTC_MONTH,
	RTC_YEAR,
};

struct s2mpu04_rtc {
	struct i2c_client *client;
	struct rtc_device *rtc_dev;
	struct mutex lock;
};

static int s2mpu04_rtc_read_reg(struct i2c_client *client, u8 reg, u8 *val)
{
	int ret = i2c_smbus_read_byte_data(client, reg);

	if (ret < 0)
		return ret;
	*val = ret;
	return 0;
}

static int s2mpu04_rtc_update(struct s2mpu04_rtc *info, u8 mask)
{
	u8 val = 0;
	int ret, i;

	ret = s2mpu04_rtc_read_reg(info->client, S2MPU04_RTC_UPDATE, &val);
	if (ret < 0)
		return ret;

	ret = i2c_smbus_write_byte_data(info->client, S2MPU04_RTC_UPDATE,
					val | mask);
	if (ret < 0)
		return ret;

	/* Wait for self-clearing update latch bit (typically < 1 ms) */
	for (i = 0; i < 20; i++) {
		usleep_range(500, 1000);
		ret = s2mpu04_rtc_read_reg(info->client, S2MPU04_RTC_UPDATE, &val);
		if (ret < 0)
			return ret;
		if (!(val & mask))
			return 0;
	}

	return -ETIMEDOUT;
}

static int s2mpu04_rtc_read_time(struct device *dev, struct rtc_time *tm)
{
	struct s2mpu04_rtc *info = dev_get_drvdata(dev);
	u8 data[RTC_NR_TIME_REGS];
	int ret;

	mutex_lock(&info->lock);
	ret = s2mpu04_rtc_update(info, RTC_RUDR_MASK);
	if (ret < 0)
		goto out;

	ret = i2c_smbus_read_i2c_block_data(info->client, S2MPU04_RTC_SEC,
					    sizeof(data), data);
	if (ret < 0)
		goto out;
	if (ret != sizeof(data)) {
		ret = -EIO;
		goto out;
	}

	tm->tm_sec = data[RTC_SEC] & 0x7f;
	tm->tm_min = data[RTC_MIN] & 0x7f;
	tm->tm_hour = data[RTC_HOUR] & 0x1f;
	tm->tm_wday = (data[RTC_WEEKDAY] & 0x7f) ? __fls(data[RTC_WEEKDAY] & 0x7f) : 0;
	tm->tm_mday = data[RTC_DATE] & 0x1f;
	tm->tm_mon = (data[RTC_MONTH] & 0x0f) - 1;
	tm->tm_year = (data[RTC_YEAR] & 0x7f) + 100;
	tm->tm_isdst = 0;

	ret = rtc_valid_tm(tm);
out:
	mutex_unlock(&info->lock);
	return ret;
}

static int s2mpu04_rtc_set_time(struct device *dev, struct rtc_time *tm)
{
	struct s2mpu04_rtc *info = dev_get_drvdata(dev);
	u8 data[RTC_NR_TIME_REGS];
	u8 ctrl;
	int ret;

	if (tm->tm_year < 100 || tm->tm_year > 227)
		return -EINVAL;

	data[RTC_SEC] = tm->tm_sec;
	data[RTC_MIN] = tm->tm_min;
	data[RTC_HOUR] = tm->tm_hour & 0x1f;
	data[RTC_WEEKDAY] = BIT(tm->tm_wday & 0x7);
	data[RTC_DATE] = tm->tm_mday;
	data[RTC_MONTH] = tm->tm_mon + 1;
	data[RTC_YEAR] = tm->tm_year - 100;

	mutex_lock(&info->lock);
	ret = s2mpu04_rtc_read_reg(info->client, S2MPU04_RTC_CTRL, &ctrl);
	if (ret < 0)
		goto out;

	/* Ensure binary mode (BCD_EN=0) and 24-hour mode (MODEL24=1) */
	ctrl = (ctrl & ~RTC_BCD_EN_MASK) | RTC_MODEL24_MASK;
	ret = i2c_smbus_write_byte_data(info->client, S2MPU04_RTC_CTRL, ctrl);
	if (ret < 0)
		goto out;

	ret = i2c_smbus_write_i2c_block_data(info->client, S2MPU04_RTC_SEC,
					     sizeof(data), data);
	if (ret < 0)
		goto out;

	ret = s2mpu04_rtc_update(info, RTC_WUDR_MASK_REV);
out:
	mutex_unlock(&info->lock);
	return ret;
}

static const struct rtc_class_ops s2mpu04_rtc_ops = {
	.read_time = s2mpu04_rtc_read_time,
	.set_time = s2mpu04_rtc_set_time,
};

#define S2MPU04_PMIC_ADDR	0x66
#define S2MPU04_REG_L23CTRL	0x3e	/* 1.8V VIO for I2C5 sensors */
#define S2MPU04_REG_L25CTRL	0x40	/* 3.3V VLED for CM36672P */
#define S2MPU04_LDO_EN_MASK	0xc0

static void s2mpu04_enable_sensor_ldos(struct i2c_client *rtc_client)
{
	struct i2c_client *pmic;
	int val;

	pmic = i2c_new_dummy_device(rtc_client->adapter, S2MPU04_PMIC_ADDR);
	if (IS_ERR(pmic))
		return;

	val = i2c_smbus_read_byte_data(pmic, S2MPU04_REG_L23CTRL);
	if (val >= 0 && (val & S2MPU04_LDO_EN_MASK) != S2MPU04_LDO_EN_MASK)
		i2c_smbus_write_byte_data(pmic, S2MPU04_REG_L23CTRL,
					  val | S2MPU04_LDO_EN_MASK);

	val = i2c_smbus_read_byte_data(pmic, S2MPU04_REG_L25CTRL);
	if (val >= 0 && (val & S2MPU04_LDO_EN_MASK) != S2MPU04_LDO_EN_MASK)
		i2c_smbus_write_byte_data(pmic, S2MPU04_REG_L25CTRL,
					  val | S2MPU04_LDO_EN_MASK);

	i2c_unregister_device(pmic);
}

static int s2mpu04_rtc_probe(struct i2c_client *client)
{
	struct s2mpu04_rtc *info;
	u8 ctrl;
	int ret;

	info = devm_kzalloc(&client->dev, sizeof(*info), GFP_KERNEL);
	if (!info)
		return -ENOMEM;

	info->client = client;
	mutex_init(&info->lock);
	i2c_set_clientdata(client, info);

	/* Quick probe read to verify the RTC bank ACKs on HSI2C2 */
	ret = s2mpu04_rtc_read_reg(client, S2MPU04_RTC_CTRL, &ctrl);
	if (ret < 0) {
		dev_err(&client->dev, "failed to read RTC_CTRL: %d\n", ret);
		return ret;
	}

	s2mpu04_enable_sensor_ldos(client);

	info->rtc_dev = devm_rtc_allocate_device(&client->dev);
	if (IS_ERR(info->rtc_dev))
		return PTR_ERR(info->rtc_dev);

	info->rtc_dev->ops = &s2mpu04_rtc_ops;
	info->rtc_dev->range_min = RTC_TIMESTAMP_BEGIN_2000;
	info->rtc_dev->range_max = RTC_TIMESTAMP_END_2099;

	ret = devm_rtc_register_device(info->rtc_dev);
	if (ret < 0)
		return ret;

	dev_info(&client->dev, "S2MPU04 RTC registered (ctrl=0x%02x)\n", ctrl);
	return 0;
}

static const struct of_device_id s2mpu04_rtc_of_match[] = {
	{ .compatible = "samsung,s2mpu04-rtc" },
	{ }
};
MODULE_DEVICE_TABLE(of, s2mpu04_rtc_of_match);

static struct i2c_driver s2mpu04_rtc_driver = {
	.driver = {
		.name = "s2mpu04-rtc",
		.of_match_table = s2mpu04_rtc_of_match,
	},
	.probe = s2mpu04_rtc_probe,
};
module_i2c_driver(s2mpu04_rtc_driver);

MODULE_DESCRIPTION("Samsung S2MPU04 PMIC RTC driver");
MODULE_LICENSE("GPL");
