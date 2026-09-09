SUMMARY = "NanoKVM Cube/PCIe physical login verification extension"
LICENSE = "MIT"
LIC_FILES_CHKSUM = "file://LICENSE;md5=3c35942c830dfe74afdd64f3eb8c0bb5"
PR = "r2"

ONEKVM_COMPONENT_GIT_URI ??= "git://github.com/onekvm/onekvm-extension-nanokvm-boot-confirm.git;protocol=https;branch=main"
ONEKVM_COMPONENT_SRCREV ??= ""
SRC_URI = "${ONEKVM_COMPONENT_GIT_URI};destsuffix=${BP}"
SRCREV = "${ONEKVM_COMPONENT_SRCREV}"
inherit pkgconfig onekvm-extension

ONEKVM_EXTENSION_ID = "nanokvm-boot-confirm"
ONEKVM_EXTENSION_API_VERSION = "2"
ONEKVM_EXTENSION_MANIFEST_TEMPLATE = "${S}/manifest.json.in"
COMPATIBLE_MACHINE = "^onekvm-nanokvm$"
PACKAGE_ARCH = "${MACHINE_ARCH}"
DEPENDS += "systemd"
RDEPENDS:${PN} += "onekvm-core onekvm-extension-host"

EXTRA_OEMAKE = "\
    -C ${S} \
    BINARY=${B}/onekvm-boot-confirm \
    DESTDIR=${D} \
    PREFIX=${ONEKVM_EXTENSION_ROOT} \
    VERSION=${PV} \
    ARCH=${TARGET_ARCH} \
"

do_configure[noexec] = "1"

do_compile() {
    oe_runmake
}

do_install() {
    oe_runmake install
}
