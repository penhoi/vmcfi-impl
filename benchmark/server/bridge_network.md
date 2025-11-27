# Allow external machine to connect a KVM virtual machine

Technical Idea: In the host, let's make the network card works in **bridge** mode rather than **ethernet** mode; then allow both host (using a virtual slave card) and guest (using a virtual master card) to collect the bridge.





## 1. In host, change the working mode of genuine network card

```shell
$ nmcli con show	# check network status before modification
$ nmcli con add ifname br0 type bridge con-name br0
$ nmcli con add type bridge-slave ifname enp0s31f6 master br0
```



## 2. In host, restart network card

```shell
$ nmcli con down "Wired connection 1"	# ifdown & ifup the network card
$ nmcli con up br0						# Now, it works in bridge mode rather than previous ethernet mode
```



## 3. VMM, defines new bridge device

   Detail of the bridge device in a file named **bridge.xml**:

   ```xml
   <network>
       <name>br0</name>
       <forward mode="bridge"/>
       <bridge name="br0"/>
   </network>
   ```

   

```shell
$ virsh net-list --all	# check the status before adding device
$ virsh net-define ./bridge.xml
$ virsh net-start br0
$ virsh net-autostart br0
$ virsh net-list --all	# check the status after adding device
```



## 4. In guest, set the source of network card to aforementioned **br0**



![nic](./nic.png)