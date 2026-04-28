#include <linux/etherdevice.h>
#include <linux/icmp.h>
#include <linux/in.h>
#include <linux/inet.h>
#include <linux/init.h>
#include <linux/ip.h>
#include <linux/kernel.h>
#include <linux/module.h>
#include <linux/netdevice.h>
#include <linux/proc_fs.h>
#include <linux/skbuff.h>
#include <linux/spinlock.h>
#include <linux/string.h>
#include <linux/uaccess.h>
#include <net/checksum.h>
#define VPING_IFNAME "vping0"
#define VPING_PROC_NAME "vping0_ipv4"
#define VPING_PROC_BUF_LEN 32

static struct net_device *vping_dev;
static struct proc_dir_entry *vping_proc_entry;
static __be32 configured_ipv4;
static DEFINE_SPINLOCK(config_lock);

static void vping_set_default_mac(struct net_device *dev)
{
	dev->dev_addr[0] = 0x02;
	dev->dev_addr[1] = 0x00;
	dev->dev_addr[2] = 0x00;
	dev->dev_addr[3] = 0x00;
	dev->dev_addr[4] = 0x00;
	dev->dev_addr[5] = 0x01;
}

static netdev_tx_t vping_xmit(struct sk_buff *skb, struct net_device *dev)
{
	struct iphdr *iph;
	struct icmphdr *icmph;
	struct ethhdr *eth;
	struct sk_buff *reply;
	__be32 local_ipv4;
	unsigned long flags;
	if (unlikely(!skb))
		return NETDEV_TX_OK;

	if (skb->protocol != htons(ETH_P_IP))
		goto drop;

	if (!pskb_may_pull(skb, sizeof(struct ethhdr) + sizeof(struct iphdr)))
		goto drop;

	iph = ip_hdr(skb);
	if (!iph || iph->version != 4 || iph->protocol != IPPROTO_ICMP)
		goto drop;

	if (!pskb_may_pull(skb, skb_network_offset(skb) + (iph->ihl * 4) +
			 sizeof(struct icmphdr)))
		goto drop;

	spin_lock_irqsave(&config_lock, flags);
	local_ipv4 = configured_ipv4;
	spin_unlock_irqrestore(&config_lock, flags);

	if (!local_ipv4 || iph->daddr != local_ipv4)
		goto drop;

	icmph = icmp_hdr(skb);
	if (icmph->type != ICMP_ECHO)
		goto drop;

	reply = alloc_skb(skb->len + NET_IP_ALIGN, GFP_ATOMIC);
	if (!reply)
		goto drop;

	skb_reserve(reply, NET_IP_ALIGN);
	skb_put_data(reply, skb->data, skb->len);
	reply->dev = dev;
	reply->protocol = htons(ETH_P_IP);
	reply->ip_summed = CHECKSUM_NONE;
	reply->pkt_type = PACKET_HOST;
	skb_reset_mac_header(reply);
	skb_set_network_header(reply, sizeof(struct ethhdr));

	eth = eth_hdr(reply);
	ether_addr_copy(eth->h_source, dev->dev_addr);
	ether_addr_copy(eth->h_dest, eth_hdr(skb)->h_source);

	iph = ip_hdr(reply);
	swap(iph->saddr, iph->daddr);
	iph->ttl = 64;
	iph->check = 0;
	iph->check = ip_fast_csum((u8 *)iph, iph->ihl);

	icmph = icmp_hdr(reply);
	icmph->type = ICMP_ECHOREPLY;
	icmph->checksum = 0;
	icmph->checksum = ip_compute_csum((void *)icmph,
					  ntohs(iph->tot_len) - (iph->ihl * 4));

	reply->protocol = eth_type_trans(reply, dev);
	netif_rx(reply);

	dev_kfree_skb(skb);
	return NETDEV_TX_OK;

drop:
	dev_kfree_skb(skb);
	return NETDEV_TX_OK;
}

static int vping_open(struct net_device *dev)
{
	netif_start_queue(dev);
	return 0;
}
static int vping_stop(struct net_device *dev)
{
	netif_stop_queue(dev);
	return 0;
}

static const struct net_device_ops vping_netdev_ops = {
	.ndo_open = vping_open,
	.ndo_stop = vping_stop,
	.ndo_start_xmit = vping_xmit,
};

static void vping_setup(struct net_device *dev)
{
	ether_setup(dev);
	dev->netdev_ops = &vping_netdev_ops;
	dev->flags |= IFF_NOARP;
	dev->features |= NETIF_F_HW_CSUM;
	dev->mtu = ETH_DATA_LEN;
	vping_set_default_mac(dev);
}

static ssize_t vping_proc_read(struct file *file, char __user *buf, size_t count,
			       loff_t *ppos)
{
	char tmp[32];
	unsigned int a, b, c, d;
	__be32 addr;
	unsigned long flags;
	int len;
	spin_lock_irqsave(&config_lock, flags);
	addr = configured_ipv4;
	spin_unlock_irqrestore(&config_lock, flags);

	if (!addr)
		len = scnprintf(tmp, sizeof(tmp), "0.0.0.0\n");
	else {
		a = (ntohl(addr) >> 24) & 0xff;
		b = (ntohl(addr) >> 16) & 0xff;
		c = (ntohl(addr) >> 8) & 0xff;
		d = ntohl(addr) & 0xff;
		len = scnprintf(tmp, sizeof(tmp), "%u.%u.%u.%u\n", a, b, c, d);
	}
	return simple_read_from_buffer(buf, count, ppos, tmp, len);
}

static ssize_t vping_proc_write(struct file *file, const char __user *buf,
				size_t count, loff_t *ppos)
{
	char tmp[VPING_PROC_BUF_LEN];
	__be32 parsed;
	unsigned long flags;
	size_t copy_len;
	int ret;
	if (count == 0)
		return 0;

	copy_len = min(count, (size_t)(VPING_PROC_BUF_LEN - 1));
	if (copy_from_user(tmp, buf, copy_len))
		return -EFAULT;
	tmp[copy_len] = '\0';
	strim(tmp);

	ret = in4_pton(tmp, -1, (u8 *)&parsed, -1, NULL);
	if (!ret)
		return -EINVAL;

	spin_lock_irqsave(&config_lock, flags);
	configured_ipv4 = parsed;
	spin_unlock_irqrestore(&config_lock, flags);

	return count;
}

static const struct proc_ops vping_proc_ops = {
	.proc_read = vping_proc_read,
	.proc_write = vping_proc_write,
};

static int __init vping_init(void)
{
	int ret;

	vping_dev = alloc_netdev(0, VPING_IFNAME, NET_NAME_UNKNOWN, vping_setup);
	if (!vping_dev)
		return -ENOMEM;

	ret = register_netdev(vping_dev);
	if (ret) {
		free_netdev(vping_dev);
		return ret;
	}

	vping_proc_entry = proc_create(VPING_PROC_NAME, 0666, NULL, &vping_proc_ops);
	if (!vping_proc_entry) {
		unregister_netdev(vping_dev);
		free_netdev(vping_dev);
		return -ENOMEM;
	}

	pr_info("vping: created interface %s and /proc/%s\n",
		vping_dev->name, VPING_PROC_NAME);
	return 0;
}

static void __exit vping_exit(void)
{
	proc_remove(vping_proc_entry);
	unregister_netdev(vping_dev);
	free_netdev(vping_dev);
	pr_info("vping: module unloaded\n");
}
module_init(vping_init);
module_exit(vping_exit);

MODULE_LICENSE("GPL");
MODULE_AUTHOR("Cursor");
MODULE_DESCRIPTION("Virtual network interface with procfs-configured IPv4 ping responder");
