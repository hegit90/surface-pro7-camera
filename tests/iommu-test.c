// SPDX-License-Identifier: GPL-2.0-only
/*
 * Test of the IPU4 driver's real memory path behind a real (emulated) VT-d.
 * QEMU's "edu" PCI device does the DMA. We take the values the driver would
 * program into the IPU MMU and make edu walk them exactly as the IPU does:
 * L1 entry -> L2 entry -> page, all by bus transactions.
 */
#include <linux/module.h>
#include <linux/pci.h>
#include <linux/delay.h>
#include <linux/iommu.h>
#include <linux/dma-map-ops.h>
#include <linux/scatterlist.h>
#include "ipu.h"
#include "ipu-bus.h"
#include "ipu-dma.h"
#include "ipu-mmu.h"
#include "ipu-fw-com.h"

static void __iomem *bar;
static struct pci_dev *pd;
static void *bounce; static dma_addr_t bounce_dma;
static int fails;
#define CHECK(c, ...) do { bool _c = (c); pr_info("IPUTEST %s: ", _c ? "PASS" : "FAIL"); pr_cont(__VA_ARGS__); pr_cont("\n"); if (!_c) fails++; } while (0)

static void edu_dma(u64 src, u64 dst, u64 n, u32 cmd)
{
	writeq(src, bar + 0x80); writeq(dst, bar + 0x88); writeq(n, bar + 0x90);
	writeq(cmd | 1, bar + 0x98);
	while (readq(bar + 0x98) & 1) msleep(5);
}
/* Device reads n bytes at a bus address, then hands them to us. */
static void dev_read(u64 bus, void *out, u32 n)
{
	memset(bounce, 0xEE, 4096);
	edu_dma(bounce_dma, 0x40000, 4096, 0);	/* clear device buffer to 0xEE */
	memset(bounce, 0, 4096);
	edu_dma(bus, 0x40000, n, 0);
	edu_dma(0x40000, bounce_dma, n, 2);
	memcpy(out, bounce, n);
}
static void dev_write(u64 bus, u8 v, u32 n)
{
	memset(bounce, v, 4096);
	edu_dma(bounce_dma, 0x40000, n, 0);
	edu_dma(0x40000, bus, n, 2);
}
static u64 walk(u64 l1_bus, u32 iova)
{
	u32 e;

	dev_read(l1_bus + (iova >> 22) * 4, &e, 4);
	dev_read(((u64)e << 12) + ((iova >> 12) & 1023) * 4, &e, 4);
	return ((u64)e << 12) + (iova & 4095);
}
static int inval;
static void fake_inval(struct ipu_mmu *m) { inval++; }

static int cell_ok(struct ipu_bus_device *a) { return 1; }
static void cell_go(struct ipu_bus_device *a) { }

/* A hostile firmware rewrites everything it can reach in shared memory. */
static void hostile_firmware(struct ipu_bus_device *adev, struct ipu_mmu *mmu, u64 l1)
{
	struct ipu_fw_syscom_queue_config in = { .queue_size = 4, .token_size = 32 }, out = in;
	struct ipu_fw_com_cfg cfg = { .num_input_queues = 1, .num_output_queues = 1, .input = &in, .output = &out, .cell_ready = cell_ok, .cell_start = cell_go };
	u32 *regs = kzalloc(4096, GFP_KERNEL);
	struct ipu_fw_com_context *c = ipu_fw_com_prepare(&cfg, adev, (void __iomem *)regs);
	void *t; u32 cfg_iova;

	if (!c) { CHECK(0, "fw com prepare"); return; }
	ipu_fw_com_open(c);
	cfg_iova = regs[1];	/* what the driver tells the firmware */
	t = ipu_send_get_token(c, 0);
	CHECK(t, "normal send works"); memset(t, 7, 32); ipu_send_put_token(c, 0);
	regs[8] = 1;	/* output queue: one message waiting */
	CHECK(ipu_recv_get_token(c, 0), "normal receive works"); ipu_recv_put_token(c, 0);
	CHECK(regs[9] == 1, "read index advanced");
	pr_info("IPUTEST INFO: device now overwrites the shared queue descriptors\n");
	dev_write(walk(l1, cfg_iova), 0x41, 128);
	t = ipu_send_get_token(c, 0);
	CHECK(t && is_vmalloc_addr(t), "send still uses its own buffer");
	if (t) { memset(t, 1, 32); ipu_send_put_token(c, 0); }
	regs[8] = 0xfffffff0; CHECK(!ipu_recv_get_token(c, 0), "wild queue index refused");
	regs[9] = 0x7fffffff; ipu_recv_put_token(c, 0); regs[6] = 0x90000000; ipu_send_put_token(c, 0);
	CHECK(1, "survived wild indices");
	ipu_fw_com_release(c, 1); kfree(regs);
}

static int __init t_init(void)
{
	struct ipu_bus_device *adev = kzalloc(sizeof(*adev), GFP_KERNEL);
	struct ipu_bus_device *aiommu = kzalloc(sizeof(*aiommu), GFP_KERNEL);
	struct ipu_mmu *mmu = kzalloc(sizeof(*mmu), GFP_KERNEL);
	struct ipu_dma_mapping *dmap = kzalloc(sizeof(*dmap), GFP_KERNEL);
	struct iommu_domain *dom;
	u8 b[64]; u8 *va, *secret; dma_addr_t h; u64 l1, bus, stale; int i, ok, r;
	struct sg_table sgt; struct page *pg[3];
	bool translating;

	pd = pci_get_device(0x1234, 0x11e8, NULL);
	if (!pd || pci_enable_device(pd)) return -ENODEV;
	pci_set_master(pd);
	bar = pci_iomap(pd, 0, 0);
	r = dma_set_mask_and_coherent(&pd->dev, DMA_BIT_MASK(39));
	dom = iommu_get_domain_for_dev(&pd->dev);
	translating = dom && (dom->type & __IOMMU_DOMAIN_PAGING);
	pr_info("IPUTEST domain type=%d translating=%d mask=%d\n", dom ? dom->type : -1, translating, r);
	bounce = dma_alloc_coherent(&pd->dev, 4096, &bounce_dma, GFP_KERNEL);

	device_initialize(&aiommu->dev); dev_set_name(&aiommu->dev, "t-mmu");
	device_initialize(&adev->dev); dev_set_name(&adev->dev, "t-isys");
	dev_set_drvdata(&aiommu->dev, mmu);
	adev->iommu = &aiommu->dev; adev->dev.dma_ops = &ipu_dma_ops;
	adev->dma_mask = DMA_BIT_MASK(32); adev->dev.dma_mask = &adev->dma_mask;
	adev->dev.coherent_dma_mask = adev->dma_mask;
	INIT_LIST_HEAD(&mmu->vma_list); mutex_init(&mmu->vma_lock);
	mmu->tlb_invalidate = fake_inval; mmu->dmap = dmap;
#ifdef OLD_DRIVER
	dmap->mmu_info = ipu_mmu_alloc();
	l1 = virt_to_phys(dmap->mmu_info->pgtbl);
#else
	dmap->mmu_info = ipu_mmu_alloc(&pd->dev);
	l1 = dmap->mmu_info->pgtbl_dma;
#endif
	dmap->mmu_info->dmap = dmap;
	init_iova_domain(&dmap->iovad, SZ_4K, 1); iova_cache_get();

	/* 1. driver-allocated buffer, non-contiguous, walked by the device */
	va = dma_alloc_attrs(&adev->dev, 5 * 4096 + 100, &h, GFP_KERNEL, 0);
	CHECK(va, "driver allocates a 6 page buffer, ipu address %pad", &h);
	for (i = 0; i < 6; i++) memset(va + i * 4096, 0x10 + i, 4096);
	for (i = ok = 0; i < 6; i++) { dev_read(walk(l1, h + i * 4096), b, 64); ok += b[0] == 0x10 + i && b[63] == 0x10 + i; }
	CHECK(ok == 6, "device reads all pages through both MMUs (%d/6)", ok);
	for (i = ok = 0; i < 6; i++) { dev_write(walk(l1, h + i * 4096 + 256), 0xA0 + i, 64); ok += va[i * 4096 + 256] == 0xA0 + i && va[i * 4096 + 255] == 0x10 + i; }
	CHECK(ok == 6, "device writes all pages through both MMUs (%d/6)", ok);
	dma_sync_single_for_cpu(&adev->dev, h + 100, 9000, DMA_BIDIRECTIONAL);
	CHECK(ipu_mmu_iova_to_phys(dmap->mmu_info, h) == page_to_phys(vmalloc_to_page(va)), "reverse lookup returns the true physical page");

	/* 2. unmapped IPU address lands on the dummy page */
	dev_read(walk(l1, 0x100000), b, 64);
	CHECK(b[0] != 0xEE, "unmapped ipu address reads the dummy page (%02x)", b[0]);

	/* 3. the point of all this: memory that was never handed over */
	secret = (u8 *)__get_free_page(GFP_KERNEL); memset(secret, 0x5C, 4096);
	dev_read(virt_to_phys(secret), b, 64);
	pr_info("IPUTEST INFO: device reads kernel secret: %s\n", b[0] == 0x5C ? "YES, EXPOSED" : "no, blocked");
	dev_write(virt_to_phys(secret), 0x66, 64);
	pr_info("IPUTEST INFO: device overwrites kernel secret: %s\n", secret[0] == 0x66 ? "YES, EXPOSED" : "no, blocked");
	if (translating) CHECK(b[0] != 0x5C && secret[0] == 0x5C, "kernel memory is out of reach");

	/* 4. access ends with the mapping */
	stale = walk(l1, h); inval = 0;
	dma_free_attrs(&adev->dev, 5 * 4096 + 100, va, h, 0);
	CHECK(inval == 1, "ipu address cache flushed on free");
	if (translating) { iommu_flush_iotlb_all(dom); dev_read(stale, b, 64); CHECK(b[0] == 0xEE || b[0] == 0, "old address is dead after free (%02x)", b[0]); }

	/* 5. scatterlist path, used for frames and firmware */
	for (i = 0; i < 3; i++) { pg[i] = alloc_page(GFP_KERNEL); memset(page_address(pg[i]), 0x31 + i, 4096); }
	swap(pg[0], pg[2]);
	r = sg_alloc_table_from_pages(&sgt, pg, 3, 0, 3 * 4096, GFP_KERNEL);
	r = dma_map_sgtable(&adev->dev, &sgt, DMA_BIDIRECTIONAL, 0);
	CHECK(!r, "scatterlist mapped");
	h = sg_dma_address(sgt.sgl);
	for (i = ok = 0; i < 3; i++) { dev_read(walk(l1, h + i * 4096), b, 64); ok += b[0] == ((u8 *)page_address(pg[i]))[0]; }
	CHECK(ok == 3, "device reads scatterlist pages (%d/3)", ok);
	dma_unmap_sgtable(&adev->dev, &sgt, DMA_BIDIRECTIONAL, 0); sg_free_table(&sgt);

	/* 6. same page many times, as the trash buffer does; crosses an L1 slot */
#ifndef OLD_DRIVER
	CHECK(!ipu_mmu_set_shared_page(dmap->mmu_info, pg[0]), "shared page set");
#endif
	for (i = r = 0; i < 2048 && !r; i++) r = ipu_mmu_map(dmap->mmu_info, 0x1ff000 + i * 4096ul, page_to_phys(pg[0]), 4096);
	CHECK(!r, "one page mapped 2048 times across tables");
	CHECK(ipu_mmu_map(dmap->mmu_info, 0x1ff000, page_to_phys(pg[1]), 4096) == -EBUSY, "double mapping refused");
	bus = walk(l1, 0x1ff000 + 2047 * 4096ul); dev_read(bus, b, 64);
	CHECK(b[0] == 0x33, "last of them readable");
	CHECK(ipu_mmu_unmap(dmap->mmu_info, 0x1ff000, 2048 * 4096ul) == 2048 * 4096ul, "all unmapped");

	/* 7. churn, for the leak checkers */
	for (i = r = 0; i < 40; i++) { va = dma_alloc_attrs(&adev->dev, 200 * 4096, &h, GFP_KERNEL, 0); if (!va) { r = 1; break; } dma_free_attrs(&adev->dev, 200 * 4096, va, h, 0); }
	CHECK(!r, "40 allocate/free cycles");

	hostile_firmware(adev, mmu, l1);

	ipu_mmu_destroy(dmap->mmu_info); put_iova_domain(&dmap->iovad); iova_cache_put();
	for (i = 0; i < 3; i++) __free_page(pg[i]);
	free_page((unsigned long)secret);
	dma_free_coherent(&pd->dev, 4096, bounce, bounce_dma);
	pr_info("IPUTEST DONE failures=%d\n", fails);
	return 0;
}
static void __exit t_exit(void) { }
module_init(t_init); module_exit(t_exit);
MODULE_LICENSE("GPL");
