#ifndef DOSBOX_VGA_BANK_RECONSTRUCTION_H
#define DOSBOX_VGA_BANK_RECONSTRUCTION_H
// Native bank offsets are derived from logical bank registers/granularity or
// integrated-device offset registers. No page publication or raster setup.
template<class Banks,class Integrated>
void VGA_RebuildBankOffsets(Banks &banks,const Integrated &device,bool integrated) {
    if(integrated) {
        banks.bank_read_full=device.rbank_offset & (~0xFFFu);
        banks.bank_write_full=device.wbank_offset & (~0xFFFu);
    } else {
        banks.bank_read_full=banks.bank_read*banks.bank_size;
        banks.bank_write_full=banks.bank_write*banks.bank_size;
    }
}
#endif
