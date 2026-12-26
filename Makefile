
BUILD_DIR := $(if $(BUILD_DIR),$(BUILD_DIR),build-release)
TOOLS_DIR := $(realpath $(CURDIR)/tools)

CMAKE := cmake

APX_PROJECT_TITLE := "APX Ground Control"

all: configure build

configure:
	@$(CMAKE) -DCMAKE_BUILD_TYPE=Release -H. -B$(BUILD_DIR) -G "Unix Makefiles"

build:
	@$(CMAKE) --build $(BUILD_DIR)

bundle:
	$(CMAKE) --build $(BUILD_DIR) --target deploy_bundle

package:
	$(CMAKE) --build $(BUILD_DIR) --target deploy_package

release-package: configure package

# Android package (apk), built in its own directory. The environment gives the paths:
#   QT_ANDROID_PATH   Qt for Android, as ~/Qt/6.12.0/android_arm64_v8a
#   QT_HOST_PATH      Qt of this computer of the same version, as ~/Qt/6.12.0/gcc_64
#   ANDROID_SDK_ROOT  Android SDK
#   ANDROID_NDK_ROOT  Android NDK
# and the key to sign the package with, not signed without it:
#   QT_ANDROID_KEYSTORE_PATH, QT_ANDROID_KEYSTORE_ALIAS,
#   QT_ANDROID_KEYSTORE_STORE_PASS, QT_ANDROID_KEYSTORE_KEY_PASS
ANDROID_BUILD_DIR := $(if $(ANDROID_BUILD_DIR),$(ANDROID_BUILD_DIR),build-android)

android-configure:
	@for v in QT_ANDROID_PATH QT_HOST_PATH ANDROID_SDK_ROOT ANDROID_NDK_ROOT; do \
		eval "p=\$$$$v"; \
		if [ ! -d "$$p" ]; then echo "$$v is not set or is not a directory: '$$p'"; exit 1; fi; \
	done
	@$(CMAKE) -DCMAKE_BUILD_TYPE=Release -H. -B$(ANDROID_BUILD_DIR) -G Ninja \
		-DCMAKE_TOOLCHAIN_FILE="$(QT_ANDROID_PATH)/lib/cmake/Qt6/qt.toolchain.cmake" \
		-DQT_HOST_PATH="$(QT_HOST_PATH)" \
		-DANDROID_SDK_ROOT="$(ANDROID_SDK_ROOT)" \
		-DANDROID_NDK_ROOT="$(ANDROID_NDK_ROOT)"

android-package: android-configure
	$(CMAKE) --build $(ANDROID_BUILD_DIR) --target deploy_package

doc:
	$(CMAKE) --build $(BUILD_DIR) --target doc

# update materialdesignicons
# https://github.com/Templarian/MaterialDesign-Webfont
ICONS_PATH := $(CURDIR)/resources/icons/material-icons
ICONS_BUILD_DIR := $(BUILD_DIR)/icons

update-icons:
	@echo "Updating icons..."
	@mkdir -p $(ICONS_BUILD_DIR)
	@cd $(ICONS_BUILD_DIR); \
		curl -L https://codeload.github.com/Templarian/MaterialDesign-Webfont/zip/master --output icons.zip; \
		rm -fR MaterialDesign-Webfont-master;\
		unzip icons.zip
	@cp -f $(ICONS_BUILD_DIR)/MaterialDesign-Webfont-master/fonts/materialdesignicons-webfont.ttf $(ICONS_PATH).ttf
	@python $(TOOLS_DIR)/make_icons.py --src=$(ICONS_BUILD_DIR)/MaterialDesign-Webfont-master/css/materialdesignicons.css --dest=$(ICONS_PATH).json



.PHONY: update-icons build package configure doc android-configure android-package


include Docker.mk
include shared/tools/Release.mk
include shared/tools/Submodules.mk
include docs/Docs.mk
