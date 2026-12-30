// SPDX-License-Identifier: GPL-2.0-only
/*
 * Silicon Mitus SM5703 Fuel Gauge driver (read-only mainline port)
 *
 * Exposes battery capacity (%), voltage (uV), OCV (uV), current (uA),
 * temperature (0.1 C) and charging status via power_supply for UPower/Phosh.
 */

#include <linux/i2c.h>
#include <linux/module.h>
#include <linux/of.h>
#include <linux/power_supply.h>

#define SM5703_REG_DEVICE_ID		0x00
#define SM5703_REG_SOC			0x05
#define SM5703_REG_OCV			0x06
#define SM5703_REG_VOLTAGE		0x07
#define SM5703_REG_CURRENT		0x08
#define SM5703_REG_TEMPERATURE		0x09

struct sm5703_fg {
	struct i2c_client *client;
	struct power_supply *psy;
};

static int sm5703_fg_read_word(struct sm5703_fg *fg, u8 reg)
{
	return i2c_smbus_read_word_data(fg->client, reg);
}

static int sm5703_fg_get_capacity(struct sm5703_fg *fg, int *val)
{
	int ret = sm5703_fg_read_word(fg, SM5703_REG_SOC);

	if (ret < 0)
		return ret;

	*val = clamp_val((ret >> 8) & 0xff, 0, 100);
	return 0;
}

static int sm5703_fg_get_mv(struct sm5703_fg *fg, u8 reg, int *val)
{
	int ret = sm5703_fg_read_word(fg, reg);
	int mv;

	if (ret < 0)
		return ret;

	mv = ((ret & 0x0700) >> 8) * 1000;
	mv += ((ret & 0x00ff) * 1000) / 256;
	*val = mv;
	return 0;
}

static int sm5703_fg_get_current_ma(struct sm5703_fg *fg, int *val)
{
	int ret = sm5703_fg_read_word(fg, SM5703_REG_CURRENT);
	int ma;

	if (ret < 0)
		return ret;

	ma = ((ret & 0x0700) >> 8) * 1000;
	ma += ((ret & 0x00ff) * 1000) / 256;
	if (ret & 0x8000)
		ma = -ma;
	*val = ma;
	return 0;
}

static int sm5703_fg_get_temp(struct sm5703_fg *fg, int *val)
{
	int ret = sm5703_fg_read_word(fg, SM5703_REG_TEMPERATURE);
	int temp;

	if (ret < 0)
		return ret;

	temp = ((ret & 0x7f00) >> 8) * 10;
	temp += ((ret & 0x00ff) * 10) / 256;
	if (ret & 0x8000)
		temp = -temp;
	*val = temp;
	return 0;
}

static int sm5703_fg_get_property(struct power_supply *psy,
				  enum power_supply_property psp,
				  union power_supply_propval *val)
{
	struct sm5703_fg *fg = power_supply_get_drvdata(psy);
	int ret, mv, ma, cap;

	switch (psp) {
	case POWER_SUPPLY_PROP_PRESENT:
		val->intval = 1;
		return 0;
	case POWER_SUPPLY_PROP_TECHNOLOGY:
		val->intval = POWER_SUPPLY_TECHNOLOGY_LION;
		return 0;
	case POWER_SUPPLY_PROP_CAPACITY:
		return sm5703_fg_get_capacity(fg, &val->intval);
	case POWER_SUPPLY_PROP_VOLTAGE_NOW:
		ret = sm5703_fg_get_mv(fg, SM5703_REG_VOLTAGE, &mv);
		if (!ret)
			val->intval = mv * 1000;
		return ret;
	case POWER_SUPPLY_PROP_VOLTAGE_OCV:
		ret = sm5703_fg_get_mv(fg, SM5703_REG_OCV, &mv);
		if (!ret)
			val->intval = mv * 1000;
		return ret;
	case POWER_SUPPLY_PROP_CURRENT_NOW:
		ret = sm5703_fg_get_current_ma(fg, &ma);
		if (!ret)
			val->intval = ma * 1000;
		return ret;
	case POWER_SUPPLY_PROP_TEMP:
		return sm5703_fg_get_temp(fg, &val->intval);
	case POWER_SUPPLY_PROP_STATUS:
		ret = sm5703_fg_get_current_ma(fg, &ma);
		if (ret)
			return ret;
		ret = sm5703_fg_get_capacity(fg, &cap);
		if (ret)
			cap = 50;
		if (cap >= 100 && ma >= 0)
			val->intval = POWER_SUPPLY_STATUS_FULL;
		else if (ma > 5)
			val->intval = POWER_SUPPLY_STATUS_CHARGING;
		else
			val->intval = POWER_SUPPLY_STATUS_DISCHARGING;
		return 0;
	default:
		return -EINVAL;
	}
}

static enum power_supply_property sm5703_fg_props[] = {
	POWER_SUPPLY_PROP_STATUS,
	POWER_SUPPLY_PROP_PRESENT,
	POWER_SUPPLY_PROP_TECHNOLOGY,
	POWER_SUPPLY_PROP_CAPACITY,
	POWER_SUPPLY_PROP_VOLTAGE_NOW,
	POWER_SUPPLY_PROP_VOLTAGE_OCV,
	POWER_SUPPLY_PROP_CURRENT_NOW,
	POWER_SUPPLY_PROP_TEMP,
};

static const struct power_supply_desc sm5703_fg_desc = {
	.name = "battery",
	.type = POWER_SUPPLY_TYPE_BATTERY,
	.properties = sm5703_fg_props,
	.num_properties = ARRAY_SIZE(sm5703_fg_props),
	.get_property = sm5703_fg_get_property,
};

static int sm5703_fg_probe(struct i2c_client *client)
{
	struct power_supply_config psy_cfg = {};
	struct sm5703_fg *fg;
	int id, cap = -1, mv = -1;

	fg = devm_kzalloc(&client->dev, sizeof(*fg), GFP_KERNEL);
	if (!fg)
		return -ENOMEM;

	fg->client = client;
	i2c_set_clientdata(client, fg);

	id = sm5703_fg_read_word(fg, SM5703_REG_DEVICE_ID);
	if (id < 0)
		return dev_err_probe(&client->dev, id,
				     "failed to read SM5703 FG device ID\n");

	sm5703_fg_get_capacity(fg, &cap);
	sm5703_fg_get_mv(fg, SM5703_REG_VOLTAGE, &mv);
	dev_info(&client->dev, "SM5703 fuelgauge id=0x%04x soc=%d%% vbat=%dmV\n",
		 id, cap, mv);

	psy_cfg.drv_data = fg;
	psy_cfg.fwnode = dev_fwnode(&client->dev);

	fg->psy = devm_power_supply_register(&client->dev, &sm5703_fg_desc,
					     &psy_cfg);
	if (IS_ERR(fg->psy))
		return dev_err_probe(&client->dev, PTR_ERR(fg->psy),
				     "failed to register power_supply\n");

	return 0;
}

static const struct of_device_id sm5703_fg_of_match[] = {
	{ .compatible = "siliconmitus,sm5703-fuelgauge" },
	{ .compatible = "samsung,sm5703-fuelgauge" },
	{ }
};
MODULE_DEVICE_TABLE(of, sm5703_fg_of_match);

static const struct i2c_device_id sm5703_fg_id[] = {
	{ "sm5703-fuelgauge" },
	{ }
};
MODULE_DEVICE_TABLE(i2c, sm5703_fg_id);

static struct i2c_driver sm5703_fg_driver = {
	.driver = {
		.name = "sm5703-fuelgauge",
		.of_match_table = sm5703_fg_of_match,
	},
	.probe = sm5703_fg_probe,
	.id_table = sm5703_fg_id,
};
module_i2c_driver(sm5703_fg_driver);

MODULE_DESCRIPTION("Silicon Mitus SM5703 Fuel Gauge Driver");
MODULE_LICENSE("GPL");
