#!/usr/bin/env python3
"""Print amd or nvidia when a discrete card of that vendor is present.

Intel, integrated graphics, and software renderers are ignored. The installer
uses this so it can ask before putting the live model on disk.
"""

import ctypes
import sys


AMD = 0x1002
NVIDIA = 0x10DE
DISCRETE = 2


class ApplicationInfo(ctypes.Structure):
    _fields_ = [
        ("sType", ctypes.c_uint32),
        ("pNext", ctypes.c_void_p),
        ("pApplicationName", ctypes.c_char_p),
        ("applicationVersion", ctypes.c_uint32),
        ("pEngineName", ctypes.c_char_p),
        ("engineVersion", ctypes.c_uint32),
        ("apiVersion", ctypes.c_uint32),
    ]


class InstanceInfo(ctypes.Structure):
    _fields_ = [
        ("sType", ctypes.c_uint32),
        ("pNext", ctypes.c_void_p),
        ("flags", ctypes.c_uint32),
        ("pApplicationInfo", ctypes.POINTER(ApplicationInfo)),
        ("enabledLayerCount", ctypes.c_uint32),
        ("ppEnabledLayerNames", ctypes.c_void_p),
        ("enabledExtensionCount", ctypes.c_uint32),
        ("ppEnabledExtensionNames", ctypes.c_void_p),
    ]


class DeviceProperties(ctypes.Structure):
    _fields_ = [
        ("apiVersion", ctypes.c_uint32),
        ("driverVersion", ctypes.c_uint32),
        ("vendorID", ctypes.c_uint32),
        ("deviceID", ctypes.c_uint32),
        ("deviceType", ctypes.c_uint32),
        ("deviceName", ctypes.c_char * 256),
    ]


def main():
    try:
        vulkan = ctypes.CDLL("libvulkan.so.1")
    except OSError:
        return 1
    vulkan.vkCreateInstance.argtypes = [ctypes.c_void_p, ctypes.c_void_p, ctypes.POINTER(ctypes.c_void_p)]
    vulkan.vkCreateInstance.restype = ctypes.c_int
    vulkan.vkEnumeratePhysicalDevices.argtypes = [
        ctypes.c_void_p, ctypes.POINTER(ctypes.c_uint32), ctypes.c_void_p
    ]
    vulkan.vkEnumeratePhysicalDevices.restype = ctypes.c_int
    vulkan.vkGetPhysicalDeviceProperties.argtypes = [ctypes.c_void_p, ctypes.POINTER(DeviceProperties)]
    vulkan.vkGetPhysicalDeviceProperties.restype = None
    vulkan.vkDestroyInstance.argtypes = [ctypes.c_void_p, ctypes.c_void_p]
    vulkan.vkDestroyInstance.restype = None

    app = ApplicationInfo(0, None, b"kvision", 0, b"kvision", 0, 1 << 22)
    info = InstanceInfo(1, None, 0, ctypes.pointer(app), 0, None, 0, None)
    instance = ctypes.c_void_p()
    if vulkan.vkCreateInstance(ctypes.byref(info), None, ctypes.byref(instance)) != 0 or not instance.value:
        return 1
    try:
        count = ctypes.c_uint32(0)
        if vulkan.vkEnumeratePhysicalDevices(instance, ctypes.byref(count), None) != 0:
            return 1
        if count.value == 0:
            return 1
        devices = (ctypes.c_void_p * count.value)()
        if vulkan.vkEnumeratePhysicalDevices(instance, ctypes.byref(count), devices) != 0:
            return 1
        found = None
        for index in range(count.value):
            props = DeviceProperties()
            vulkan.vkGetPhysicalDeviceProperties(devices[index], ctypes.byref(props))
            if props.deviceType != DISCRETE:
                continue
            if props.vendorID == AMD and found != "amd":
                found = "amd"
            elif props.vendorID == NVIDIA and found is None:
                found = "nvidia"
        if found is None:
            return 1
        sys.stdout.write(found + "\n")
        return 0
    finally:
        vulkan.vkDestroyInstance(instance, None)


if __name__ == "__main__":
    sys.exit(main())
