## Nitid 0.14.1, commit 48c7289, 2026-12-15

| Case | Program | Result | |
|---|---|---|---|
| A. no Vulkan driver, no terminal | nitid | message box: "Vulkan isn't working (no VK_KHR_get_physical_device_properties2): Nitid<br>needs NVIDIA's driver with its Vulkan part (nvidia-utils on Arch). If you<br>just updated the driver, restart the PC." (longest line 73); exit 1; output: the same text | ✅ |
| A. no CUDA device, no terminal | nitid | message box: "NVIDIA's driver can't start CUDA (error 100). If you just updated the driver,<br>restart the PC." (longest line 77); exit 1; output: the same text | ✅ |
| B. no Vulkan driver, from a terminal | nitid | no message box; exit 1; terminal: "nitid: Vulkan isn't working (no VK_KHR_get_physical_device_properties2): Nitid needs NVIDIA's driver with its Vulkan part (nvidia-utils on Arch). If you just updated the driver, restart the PC." | ✅ |
| C. normal start, from the app menu | nitid | no message box; exit 0 | ✅ |
| C. a file that doesn't exist, from the app menu | nitid | no message box; exit 0; journal: "nitid: Can't open /tmp/nitid-no-such-file.mp4: No such file or directory" | ✅ |
| A. no Vulkan driver, no terminal | nitid-qt | message box: "Vulkan isn't working: Nitid needs NVIDIA's driver with its Vulkan part (nvidia-utils<br>on Arch). If you just updated the driver, restart the PC." (longest line 84); exit 1; output: the same text | ✅ |
| A. no CUDA device, no terminal | nitid-qt | message box: "NVIDIA's driver can't start CUDA (error 100). If you just updated the driver,<br>restart the PC." (longest line 77); exit 1; output: the same text | ✅ |
| B. no Vulkan driver, from a terminal | nitid-qt | no message box; exit 1; terminal: "nitid-qt: Vulkan isn't working: Nitid needs NVIDIA's driver with its Vulkan part (nvidia-utils on Arch). If you just updated the driver, restart the PC." | ✅ |
| C. normal start, from the app menu | nitid-qt | no message box; exit 0 | ✅ |
| C. a file that doesn't exist, from the app menu | nitid-qt | no message box; exit 0; journal: "nitid: Can't open /tmp/nitid-no-such-file.mp4: No such file or directory" | ✅ |

**All passed.**
