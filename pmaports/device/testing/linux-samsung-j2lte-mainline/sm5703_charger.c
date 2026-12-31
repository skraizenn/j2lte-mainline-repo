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
#include <linux/leds.h>
#include <linux/module.h>
#include <linux/mutex.h>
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
#define SM5703_FLEDCNTL1	0x14
#define SM5703_FLEDCNTL4	0x17
#define SM5703_LDOOUT2CNTL	0x1B
#define SM5703_LDOOUT3CNTL	0x1C
#define SM5703_DEVICE_ID	0x1E
#define SM5703_STATUS5		0x6B

#define SM5703_OPMODE_MASK	0x07
#define SM5703_OPMODE_FLASH_BST	0x06

#define SM5703_FLEDEN_MASK	0x03
#define SM5703_FLEDEN_DISABLE	0x00
#define SM5703_FLEDEN_MOVIE	0x01
#define SM5703_IMLED_MASK	0x1F

#define SM5703_LDO2_EN		BIT(3)
#define SM5703_LDO2_VSEL_MASK	0x07
#define SM5703_LDO2_3V3		0x07
#define SM5703_LDO3_3V0		0x04

#define SM5703_STATUS3_DONE	BIT(3)
#define SM5703_STATUS3_TOPOFF	BIT(2)
#define SM5703_STATUS3_CHGON	BIT(0)

#define SM5703_STATUS5_VBUSOVP	BIT(7)
#define SM5703_STATUS5_VBUSUVLO	BIT(6)

#define SM5703_VBUSLIMIT_MASK	0x3F

struct sm5703_charger {
	struct i2c_client *client;
	struct power_supply *psy;
	struct led_classdev torch_cdev;
	struct led_classdev vib_cdev;
	struct mutex lock;
	u8 saved_opmode;
	bool torch_on;
};

static int sm5703_read(struct i2c_client *client, u8 reg)
{
	return i2c_smbus_read_byte_data(client, reg);
}

static int sm5703_update_bits(struct i2c_client *client, u8 reg, u8 mask, u8 val)
{
	int cur = sm5703_read(client, reg);

	if (cur < 0)
		return cur;
	return i2c_smbus_write_byte_data(client, reg, (cur & ~mask) | (val & mask));
}

static int sm5703_torch_set(struct led_classdev *cdev,
			    enum led_brightness brightness)
{
	struct sm5703_charger *chg = container_of(cdev, struct sm5703_charger,
						  torch_cdev);
	int ret = 0;

	mutex_lock(&chg->lock);
	if (brightness == LED_OFF) {
		ret = sm5703_update_bits(chg->client, SM5703_FLEDCNTL1,
					 SM5703_FLEDEN_MASK,
					 SM5703_FLEDEN_DISABLE);
		if (chg->torch_on) {
			sm5703_update_bits(chg->client, SM5703_CNTL,
					   SM5703_OPMODE_MASK,
					   chg->saved_opmode);
			chg->torch_on = false;
		}
	} else {
		u8 cur = min_t(unsigned int, brightness, SM5703_IMLED_MASK);

		if (!chg->torch_on) {
			int cntl = sm5703_read(chg->client, SM5703_CNTL);

			if (cntl >= 0)
				chg->saved_opmode = cntl & SM5703_OPMODE_MASK;
			sm5703_update_bits(chg->client, SM5703_CNTL,
					   SM5703_OPMODE_MASK,
					   SM5703_OPMODE_FLASH_BST);
			chg->torch_on = true;
		}
		ret = sm5703_update_bits(chg->client, SM5703_FLEDCNTL4,
					 SM5703_IMLED_MASK, cur);
		if (!ret)
			ret = sm5703_update_bits(chg->client, SM5703_FLEDCNTL1,
						 SM5703_FLEDEN_MASK,
						 SM5703_FLEDEN_MOVIE);
	}
	mutex_unlock(&chg->lock);
	return ret;
}

static int sm5703_vib_set(struct led_classdev *cdev,
			  enum led_brightness brightness)
{
	struct sm5703_charger *chg = container_of(cdev, struct sm5703_charger,
						  vib_cdev);
	int ret;

	mutex_lock(&chg->lock);
	if (brightness == LED_OFF)
		ret = sm5703_update_bits(chg->client, SM5703_LDOOUT2CNTL,
					 SM5703_LDO2_EN, 0);
	else
		ret = sm5703_update_bits(chg->client, SM5703_LDOOUT2CNTL,
					 SM5703_LDO2_EN | SM5703_LDO2_VSEL_MASK,
					 SM5703_LDO2_EN | SM5703_LDO2_3V3);
	mutex_unlock(&chg->lock);
	return ret;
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
	mutex_init(&chg->lock);
	psy_cfg.drv_data = chg;
	psy_cfg.fwnode = dev_fwnode(&client->dev);

	chg->psy = devm_power_supply_register(&client->dev,
					      &sm5703_charger_desc, &psy_cfg);
	if (IS_ERR(chg->psy))
		return PTR_ERR(chg->psy);

	chg->torch_cdev.name = "sm5703-torch";
	chg->torch_cdev.max_brightness = SM5703_IMLED_MASK;
	chg->torch_cdev.brightness_set_blocking = sm5703_torch_set;
	if (devm_led_classdev_register(&client->dev, &chg->torch_cdev))
		dev_warn(&client->dev, "failed to register torch LED\n");

	chg->vib_cdev.name = "sm5703-vibrator";
	chg->vib_cdev.max_brightness = 1;
	chg->vib_cdev.brightness_set_blocking = sm5703_vib_set;
	if (devm_led_classdev_register(&client->dev, &chg->vib_cdev))
		dev_warn(&client->dev, "failed to register vibrator LED\n");

	/* Enable VDD_3.0V_SENSOR (LDO3) for CM36672P proximity sensor */
	sm5703_update_bits(chg->client, SM5703_LDOOUT3CNTL,
			   SM5703_LDO2_EN | SM5703_LDO2_VSEL_MASK,
			   SM5703_LDO2_EN | SM5703_LDO3_3V0);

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
