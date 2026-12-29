include $(TOPDIR)/rules.mk

PKG_NAME:=seeder_monitor
PKG_VERSION:=2.0
PKG_RELEASE:=1

include $(INCLUDE_DIR)/package.mk

define Package/$(PKG_NAME)
  SECTION:=utils
  CATEGORY:=Utilities
  TITLE:=Seeder 8-Row Monitor Web UI & UART Service
  DEPENDS:=+kmod-usb-serial +kmod-usb-serial-pl2303 +port_listen
  PKGARCH:=all
endef

define Package/$(PKG_NAME)/description
  Web dashboard and background UART telemetry service for 8-row seeder monitor
  (Arduino Master + PL2303 or Maple Mini on Orange Pi Zero / OpenWrt).
endef

define Package/$(PKG_NAME)/postrm
#!/bin/sh
    # Очистка веб-интерфейса
    sed -i "/seeder_monitor\/control.cgi/d" /www/menu.html 2> /dev/null || true
    rm -rf /www/cgi-bin/modules/seeder_monitor 2> /dev/null || true
endef

define Build/Prepare
	mkdir -p $(PKG_BUILD_DIR)
endef

define Build/Configure
endef

define Build/Compile
endef

define Package/$(PKG_NAME)/install
	$(INSTALL_DIR) $(1)/etc/uci-defaults
	$(INSTALL_BIN) ./files/uci_defaults_seeder_monitor $(1)/etc/uci-defaults/51-uci_defaults_seeder_monitor

	$(INSTALL_DIR) $(1)/www/seeder_monitor
	$(INSTALL_BIN) ./files/seeder_monitor.html $(1)/www/seeder_monitor/index.html
	$(INSTALL_DIR) $(1)/www/cgi-bin/modules/seeder_monitor
	$(INSTALL_BIN) ./files/control.cgi $(1)/www/cgi-bin/modules/seeder_monitor/
	$(INSTALL_DATA) ./files/index.html $(1)/www/cgi-bin/modules/seeder_monitor/
	$(INSTALL_BIN) ./files/cmd $(1)/www/cgi-bin/modules/seeder_monitor/
	$(INSTALL_BIN) ./files/data.cgi $(1)/www/cgi-bin/modules/seeder_monitor/
endef

$(eval $(call BuildPackage,$(PKG_NAME)))
