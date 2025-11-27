# Setup the environment for my elfwriter

## 1. ELF-writer is based on pwntools
```shell
git clone https://github.com/Gallopsled/pwntools.git
git checkout -b V47 4.7.0
```

## 2. Software dependencies

```shell
pip3 install pysocks
pip3 install colored_traceback
pip3 install serial
pip3 install psutil
pip3 install pyelftools
pip3 install intervaltree
```

## 3. Patch pwntools

```shell
cd pwntools-patch
bash do_patch.sh
```

## 4. Usage of ELF-writer

```shell
python3 switch_ret_nop.py hello
```

