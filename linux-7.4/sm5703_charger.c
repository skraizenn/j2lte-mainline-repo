// SPDX-License-Identifier: GPL-2.0-only
/*
 * Minimal read-only charger status driver for Silicon Mitus SM5703
 * used in Samsung Galaxy J2 (2015, SM-J200F / samsung-j2lte).
 *
 * Exposes standard power_supply properties (ONLINE, STATUS, HEALTH,
 * INPUT_CURRENT_LIMIT) without overriding the autonomous hardware
 * charging configuration.
 */

#include <linux/i2c.h>
#include <linux/kernel.h>
#include <linux/module.h>
#include <linux/of.h>
#include <linux/power_supply.h>

#define SM5703_STATUS1		0x08
#define SM5703_STATUS2		0x09
#define SM5703_STATUS3		0x0A
#define SM5703_STATUS4		0x0B
#define SM5703_CNTL		0x0C
#define SM5703_VBUSCNTL		0x0D
#define SM5703_CHGCNTL1		0x0E
#define SM5703_CHGCNTL2		0x0F
#define SM5703_DEVICE_ID	0x1E
#define SM5703_STATUS5		0x6B

#define SM5703_STATUS3_DONE	BIT(3)
#define SM5703_STATUS3_TOPOFF	BIT(2)
#define SM5703_STATUS3_CHGON	BIT(0)

#define SM5703_STATUS5_VBUSOVP	BIT(7)
#define SM5703_STATUS5_VBUSUVLO	BIT(6)

#define SM5703_VBUSLIMIT_MASK	0x3F

struct sm5703_charger {
	struct i2c_client *client;
	struct power_supply *psy;
};

static int sm5703_read(struct i2c_client *client, u8 reg)
{
	return i2c_smbus_read_byte_data(client, reg);
}

static int sm5703_charger_get_property(struct power_supply *psy,
				       enum power_supply_property psp,
				       union power_supply_propval *val)
{
	struct sm5703_charger *chg = power_supply_get_drvdata(psy);
	int st3, st5, vbusctl;

	switch (psp) {
	case POWER_SUPPLY_PROP_ONLINE:
		st5 = sm5703_read(chg->client, SM5703_STATUS5);
		if (st5 < 0)
			return st5;
		/* VBUS is valid when neither UVLO nor OVP is asserted */
		val->intval = !(st5 & (SM5703_STATUS5_VBUSUVLO |
				       SM5703_STATUS5_VBUSOVP));
		return 0;

	case POWER_SUPPLY_PROP_STATUS:
		st3 = sm5703_read(chg->client, SM5703_STATUS3);
		if (st3 < 0)
			return st3;
		if (st3 & (SM5703_STATUS3_DONE | SM5703_STATUS3_TOPOFF))
			val->intval = POWER_SUPPLY_STATUS_FULL;
		else if (st3 & SM5703_STATUS3_CHGON)
			val->intval = POWER_SUPPLY_STATUS_CHARGING;
		else
			val->intval = POWER_SUPPLY_STATUS_DISCHARGING;
		return 0;

	case POWER_SUPPLY_PROP_HEALTH:
		st5 = sm5703_read(chg->client, SM5703_STATUS5);
		if (st5 < 0)
			return st5;
		if (st5 & SM5703_STATUS5_VBUSOVP)
			val->intval = POWER_SUPPLY_HEALTH_OVERVOLTAGE;
		else
			val->intval = POWER_SUPPLY_HEALTH_GOOD;
		return 0;

	case POWER_SUPPLY_PROP_INPUT_CURRENT_LIMIT:
		vbusctl = sm5703_read(chg->client, SM5703_VBUSCNTL);
		if (vbusctl < 0)
			return vbusctl;
		/* 100 mA base + 25 mA per step (0x00..0x3f -> 100..1675 mA) */
		val->intval = (100 + (vbusctl & SM5703_VBUSLIMIT_MASK) * 25) * 1000;
		return 0;

	default:
		return -EINVAL;
	}
}

static enum power_supply_property sm5703_charger_props[] = {
	POWER_SUPPLY_PROP_ONLINE,
	POWER_SUPPLY_PROP_STATUS,
	POWER_SUPPLY_PROP_HEALTH,
	POWER_SUPPLY_PROP_INPUT_CURRENT_LIMIT,
};

static const struct power_supply_desc sm5703_charger_desc = {
	.name = "sm5703-charger",
	.type = POWER_SUPPLY_TYPE_USB,
	.properties = sm5703_charger_props,
	.num_properties = ARRAY_SIZE(sm5703_charger_props),
	.get_property = sm5703_charger_get_property,
};

static int sm5703_charger_probe(struct i2c_client *client)
{
	struct power_supply_config psy_cfg = {};
	struct sm5703_charger *chg;
	int id, st1, st3, st5, cntl, vbusctl;

	id = sm5703_read(client, SM5703_DEVICE_ID);
	if (id < 0) {
		dev_err(&client->dev, "failed to read DEVICE_ID: %d\n", id);
		return id;
	}

	chg = devm_kzalloc(&client->dev, sizeof(*chg), GFP_KERNEL);
	if (!chg)
		return -ENOMEM;

	chg->client = client;
	psy_cfg.drv_data = chg;
	psy_cfg.fwnode = dev_fwnode(&client->dev);

	chg->psy = devm_power_supply_register(&client->dev,
					      &sm5703_charger_desc, &psy_cfg);
	if (IS_ERR(chg->psy))
		return PTR_ERR(chg->psy);

	st1 = sm5703_read(client, SM5703_STATUS1);
	st3 = sm5703_read(client, SM5703_STATUS3);
	st5 = sm5703_read(client, SM5703_STATUS5);
	cntl = sm5703_read(client, SM5703_CNTL);
	vbusctl = sm5703_read(client, SM5703_VBUSCNTL);

	dev_info(&client->dev,
		 "SM5703 charger ready (id=0x%02x st1=0x%02x st3=0x%02x st5=0x%02x cntl=0x%02x vbus=0x%02x)\n",
		 id, st1, st3, st5, cntl, vbusctl);
	return 0;
}

static const struct of_device_id sm5703_charger_of_match[] = {
	{ .compatible = "siliconmitus,sm5703-charger" },
	{ }
};
MODULE_DEVICE_TABLE(of, sm5703_charger_of_match);

static struct i2c_driver sm5703_charger_driver = {
	.driver = {
		.name = "sm5703-charger",
		.of_match_table = sm5703_charger_of_match,
	},
	.probe = sm5703_charger_probe,
};
module_i2c_driver(sm5703_charger_driver);

MODULE_DESCRIPTION("Silicon Mitus SM5703 read-only charger status driver");
MODULE_LICENSE("GPL");
