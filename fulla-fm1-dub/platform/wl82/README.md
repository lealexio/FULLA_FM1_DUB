# WL82 / AC7911B Platform Setup (WSL2)

## 1. Installed Environment (WSL2 Ubuntu)

Base build tools:

```bash
sudo apt update
sudo apt install -y git make cmake build-essential python3 python3-pip
```

## 2. JieLi `pi32v2` Toolchain & Post-Build Tools

Installed under `/opt/jieli/` from JieLi's official package redirects:

- Toolchain: `http://pkgman.jieliapp.com/s/linux-toolchain` (`jieli-linux-toolchains-20260730.1.tar.xz`)
- Post-build tools: `http://pkgman.jieliapp.com/s/linux-postbuild` (`jieli-linux-post-build-tools-20261215.1.tar.xz`)

Symlinks created in `/opt/jieli/`:
- `/opt/jieli/pi32v2/bin/clang` (clang 4.0.1 targeting `pi32v2`)
- `/opt/jieli/common/`
- `/opt/jieli/postbuild/` (`isd_download`, `fw_add`, `ufw_maker`, `packres`, etc.)

Before linking large SDK projects, raise the open-file limit:

```bash
ulimit -n 8192
```

## 3. JieLi SDK (`fw-AC79_AIoT_SDK`)

Cloned on the native WSL2 filesystem for fast builds:

```bash
mkdir -p ~/jieli && cd ~/jieli
git clone --depth 1 https://gitee.com/Jieli-Tech/fw-AC79_AIoT_SDK.git
```

## 4. Flashing & Recovery

- Keep `m-bootloader` at `0x00000-0x03FFF` untouched during normal app updates.
- Back up the full 1 MiB flash before writing anything.
- Use `M-Flasher` (**FLASH FIRMWARE**) to install `fulla_fm1_dub.fwsc` (browser WebMIDI updater is planned).
