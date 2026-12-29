"""Derive Lab80 from the signed Lab79 build tree. Only label and EE diagnostics."""
from pathlib import Path
import hashlib, sys
root=Path(sys.argv[1])
base=Path('out/lab79/linux')
assert root.resolve()==Path("out/lab80/linux").resolve()
def patch(filename, digest, before, after):
    orig=(base/filename).read_bytes()
    assert hashlib.sha256(orig).hexdigest()==digest,filename
    assert orig.count(before.encode())==1
    data=orig.replace(before.encode(),after.encode())
    dest=root/filename
    if dest.read_bytes()!=data:
        assert dest.read_bytes()==orig and not dest.samefile(base/filename)
        dest.write_bytes(data)

patch('drivers/net/q10ppe/q10-init.inc','c2da49d323a32cd950eaeef987ec5768dbd3bba93c47349c709104057b9bacdf',
      'lab=79 not_ready=', 'lab=80 not_ready=')
for k,fn in [('eccci/hif/q77-rx.inc','rx.inc'),('ccci_util/q77-retrieve.inc','retrieve.inc')]:
    assert (root/'drivers/misc/mediatek'/k).read_bytes()==(Path('port/lab77')/fn).read_bytes()
assert hashlib.sha256((root/'net/sched/sch_cake.c').read_bytes()).hexdigest()=='aa2c6064c6d1a95a7042926809db955a691786c024b0d7cde314de2605bac128'
anchor='\t\t\t&debug_info->dump_fatal, debug_info->type);'
patch('drivers/misc/mediatek/eccci/fsm/mdee_dumper_v5.c',
      '127242e8e2e38585e0accedaf8fea87d75efbba6d19365ad21c8ef5e817af9a7',
      anchor,anchor+r'''
		/* Exception-only, numeric v5 fields. code1 is NOT ex_type.
		 * Do not copy MD text or dereference modem addresses. */
		CCCI_ERROR_LOG(md_id, FSM,
			"q80ee class=%u type=%04X code=%08X/%08X/%08X\n",
			debug_info->type, debug_info->ex_type,
			debug_info->dump_fatal.err_code1,
			debug_info->dump_fatal.err_code2,
			debug_info->dump_fatal.err_code3);
		CCCI_ERROR_LOG(md_id, FSM,
			"q80reg pc=%08X addr=%08X lr=%08X cause=%08X status=%08X\n",
			debug_info->dump_fatal.error_pc,
			debug_info->dump_fatal.error_address,
			brief_info->info.fatalerr.error_lr,
			brief_info->info.fatalerr.error_cause,
			brief_info->info.fatalerr.error_status);''')
