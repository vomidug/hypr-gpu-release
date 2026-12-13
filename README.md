# hypr-gpu-release

Hand an NVIDIA card to a virtual machine (VFIO) and take it back **without logging out of Hyprland**.
For machines where Hyprland runs on another GPU, such as laptops with integrated AMD or Intel graphics.

> **Written with AI.** Claude (Anthropic) found the cause and wrote the code and this README; the repository owner
> directed the work and runs it on their own laptop. This project is not affiliated with Hyprland.

## Status

An experiment. Developed on one laptop: Hyprland 0.57.2, aquamarine 0.16.0, nvidia-open 620.85.02, Radeon 890M + RTX 4060 Mobile.
The original script went through `vfio` and `host` on a live session; this generalized copy has only been built so far, not run end to end.
It pokes at Hyprland internals and may crash your session. Save your work first.

## Usage

```
./gpu          # status
./gpu test     # ask Hyprland to let go of the card and take it back, drivers are not touched
./gpu vfio     # give the card to vfio-pci
./gpu host     # give it back to the nvidia driver
```

The script calls `sudo` itself, then builds and loads the plugin. `vfio` refuses to continue if a monitor is connected to the
card, X11 programs are open (Xwayland has to restart) or something else is using the card.

## Requirements

- Hyprland must render on the other GPU: put it first in `AQ_DRM_DEVICES`.
- IOMMU enabled, and the card in a group of its own.
- The card's other functions (HDMI audio, sometimes USB) reserved for vfio-pci at boot, for example
  `options vfio-pci ids=10de:22be` in `/etc/modprobe.d/`, with the IDs from `lspci -nn`.
- `jq`, `fuser` (psmisc), `g++` and the Hyprland headers.
- One NVIDIA card: with several, all of them would have to be free.

## Why a plugin is needed

A udev `remove` event makes aquamarine drop a GPU, but Hyprland 0.57 still holds a strong reference to it in its drm-lease
protocol object. The file descriptors stay open, so the driver cannot be unloaded. The plugin adds `hyprctl gpurelease`, which:

- `/dev/dri/cardN`: drops the lease object of that card
- `xwayland`: restarts Xwayland, which does not survive the above
- `hold /dev/dri/cardN` and `drop`: keep the backend alive while aquamarine handles the removal
- `/dev/dri/renderDN`: points the descriptors NVIDIA's EGL library never closes at `/dev/null`

The script unloads the driver with `rmmod`, which the kernel refuses while the card is busy. Do not replace it with a sysfs
`unbind`: on a busy NVIDIA card that can hang the kernel.

## Known gaps

- Monitors on the NVIDIA outputs after `gpu host` are untested; a new login may be needed.
- Active DRM leases (VR headsets) are untested.

## License

BSD 3-Clause.
