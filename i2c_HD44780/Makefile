# http://cyber-place.ru

include $(TOPDIR)/rules.mk

PKG_NAME:=i2c_HD44780
PKG_VERSION:=2.0
PKG_RELEASE:=1

include $(INCLUDE_DIR)/package.mk

define Package/$(PKG_NAME)/config
	choice
		prompt "Select LCD Hardware Interface Mode"
		default LCD_MODE_I2C
		depends on PACKAGE_i2c_HD44780
		help
		  Choose the hardware interface driver mode for HD44780 LCD.

		config LCD_MODE_I2C
			bool "I2C Bus expander Mode (PCF8574)"
			help
			  Classic mode for HD44780 via I2C PCF8574 board (/dev/i2c-X).

		config LCD_MODE_GPIO
			bool "Native GPIO Driver Mode (hd44780.ko)"
			help
			  High-speed native GPIO mode using custom kernel module (/dev/hd44780.X).
	endchoice
endef

define Package/$(PKG_NAME)
	SECTION:=utils
	CATEGORY:=Utilities
	TITLE:=Universal LCD monitor for HD44780 v2.0 (libgpiod v2 / I2C / Native GPIO)
	DEPENDS:=+libgpiod +LCD_MODE_I2C:i2c-tools +LCD_MODE_I2C:kmod-i2c-algo-bit +LCD_MODE_I2C:kmod-i2c-core +LCD_MODE_I2C:kmod-i2c-gpio +LCD_MODE_GPIO:kmod-hd44780-gpio-custom
endef

define Package/$(PKG_NAME)/description
 Universal LCD monitor for HD44780 screens (v2.0). Supports both I2C
 via PCF8574 expander and Native GPIO via kernel driver (/dev/hd44780.x).
 Features: W1-gpio thermostat with 4-sensors via libgpiod v2, digitemp-usb support,
 full web interface control and ring-buffer error logging.
endef

define Package/$(PKG_NAME)/conffiles
endef

define Package/$(PKG_NAME)/postrm
#!/bin/sh
if grep -qi "i2c_hd44780" /www/menu.html 2>/dev/null; then
    sed -i '/i2c_[hH][dD]44780/d' /www/menu.html
fi
rm -rf /www/modules/i2c_hd44780
rm -rf /www/cgi-bin/modules/i2c_hd44780
exit 0
endef

define Build/Prepare
	mkdir -p $(PKG_BUILD_DIR)
	$(CP) ./src/* $(PKG_BUILD_DIR)/
endef

SRC_FILES := main.c logger.c lcd_hal.c lcd_font.c sensors.c thermostat.c

define Build/Compile
	$(eval MODE_FLAG:=$(if $(CONFIG_LCD_MODE_GPIO),-DLCD_MODE_GPIO,-DLCD_MODE_I2C))
	$(TARGET_CC) $(TARGET_CFLAGS) $(TARGET_CPPFLAGS) $(MODE_FLAG) \
		-Wall -Wextra \
		$(addprefix $(PKG_BUILD_DIR)/,$(SRC_FILES)) \
		$(TARGET_LDFLAGS) -lgpiod -lpthread \
		-o $(PKG_BUILD_DIR)/i2c_HD44780

	# 2. Визначаємо фінальне слово (змінну) для підстановки
	$(eval MODE_WORD:=$(if $(CONFIG_LCD_MODE_GPIO),LCD_MODE_GPIO,LCD_MODE_I2C))

	# 3. Копіюємо чисті шаблони з ./files/ у робочу папку збірки
	cp ./files/modern_Setup.cgi $(PKG_BUILD_DIR)/

	# 4. НАДІЙНИЙ РЯДОК (Екранування зворотними косими рисками)
	sed -i 's/lcd_mode_dev=\"__LCD_MODE_TEMPLATE__\"/lcd_mode_dev=\"$(MODE_WORD)\"/g' $(PKG_BUILD_DIR)/modern_Setup.cgi
endef

define Package/$(PKG_NAME)/install
	$(INSTALL_DIR) $(1)/usr/sbin
	$(INSTALL_BIN) $(PKG_BUILD_DIR)/i2c_HD44780 $(1)/usr/sbin/
	$(INSTALL_BIN) ./files/digitemp_dem $(1)/usr/sbin/
	$(INSTALL_DIR) $(1)/usr/bin
	$(INSTALL_DATA) ./files/t_h $(1)/usr/bin/
#	$(INSTALL_DIR) $(1)/etc/config
#	$(INSTALL_DATA) ./files/i2c_HD44780.conf $(1)/etc/config/i2c_HD44780
#	$(INSTALL_DIR) $(1)/etc/init.d
#	$(INSTALL_BIN) ./files/i2c_HD44780.init $(1)/etc/init.d/
	$(INSTALL_DIR) $(1)/etc/uci-defaults
	$(INSTALL_BIN) ./files/uci_defaults_i2c_HD44780 $(1)/etc/uci-defaults/50-i2c_HD44780

	$(INSTALL_DIR) $(1)/www/modules/i2c_hd44780
	$(INSTALL_DATA) ./files/b.jpg $(1)/www/modules/i2c_hd44780/
	$(INSTALL_DATA) ./files/r.jpg $(1)/www/modules/i2c_hd44780/
	$(INSTALL_DIR) $(1)/www/cgi-bin/modules/i2c_hd44780
	$(INSTALL_BIN) ./files/index.cgi $(1)/www/cgi-bin/modules/i2c_hd44780/
	$(INSTALL_BIN) ./files/index.html $(1)/www/cgi-bin/modules/i2c_hd44780/
	$(INSTALL_BIN) ./files/Save.cgi $(1)/www/cgi-bin/modules/i2c_hd44780/
	$(INSTALL_BIN) ./files/get_temp.cgi $(1)/www/cgi-bin/modules/i2c_hd44780/
	$(INSTALL_BIN) ./files/Setup.cgi $(1)/www/cgi-bin/modules/i2c_hd44780/Setup.cgi
endef

$(eval $(call BuildPackage,$(PKG_NAME)))
