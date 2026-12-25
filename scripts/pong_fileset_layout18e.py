"""22G100 collection layout adaptation, retaining all native kext addresses.

The smaller Darwin24 collection cannot put the rebuilt kernel after every
kext. Place it before retained executable code, which is the ordering XNU's
LAST marker uses. Expand read-only constants into a proven vacant read-only
header hole; retained kext header resources keep their original permissions.
"""
import types


def install(kit):
    path = kit/'fileset_layout.py'
    source = path.read_text()
    changes = {
        "const = self.roots['__DATA_CONST']\n        self.reserve('__DATA_CONST', const['va'])":
        """const = self.roots['__DATA_CONST']
        required_const = align(self.segment('__DATA_CONST')['size']) + self.segment('__LASTDATA_CONST')['size']
        first_kept = min(b for b,e in self.occupied if const['va'] <= b < const['va']+const['size'])
        if required_const > first_kept-const['va']:
            begin = self.hole('__PRELINK_TEXT', required_const)
            header = self.roots['__PRELINK_TEXT']
            end = const['va']+const['size']
            header['size'] = header['filesize'] = begin-header['va']
            const['va'],const['fileoff'] = begin,begin-cache.base
            const['size'] = const['filesize'] = end-begin
        self.reserve('__DATA_CONST', const['va'])""",
        "self.reserve('__TEXT_EXEC', align(end_kept))":
        "self.reserve('__TEXT_EXEC', self.hole('__TEXT_EXEC', align(self.segment('__TEXT_EXEC')['size'])+self.segment('__KLD')['size']))",
        "code_end = self.end('__KLD')": "code_end = max(align(end_kept),self.end('__KLD'))",
        "self.reserve('__DATA', self.roots['__DATA']['va'])":
        """data = self.roots['__DATA']
        first_data = min(b for b,e in self.occupied if data['va'] <= b < data['va']+data['size'])
        if self.segment('__DATA')['size'] > first_data-data['va']:
            # PRELINK_INFO is already moved into a separate mapping below.
            # Its old, unoccupied extent can hold source kernel RW data,
            # leaving all retained kext data after the kernel's end marker.
            end = data['va']+data['size']
            begin = align(code_end)
            if begin+self.segment('__DATA')['size'] > first_data:
                raise ValueError('No vacant22G100 source-data extent before retained kext data')
            data['va'],data['fileoff'] = begin,begin-cache.base
            data['size'] = data['filesize'] = end-begin
        self.reserve('__DATA', data['va'])""",
        'for begin, end in sorted(self.occupied):':
        "for begin, end in sorted(self.occupied + [(v,v+self.segment(n)['size']) for n,v in self.placements.items() if self.segment(n)['size']]):",
    }
    for before,after in changes.items():
        if source.count(before) != 1:
            raise RuntimeError('Review changed upstream layout before using22G100: '+before)
        source = source.replace(before,after)
    module = types.ModuleType('pong_fileset_layout22g100')
    module.__file__ = str(path)
    exec(compile(source,str(path),'exec'),module.__dict__)
    class PongLayout(module.Layout):
        def validate(self):
            super().validate()
            # Darwin24 arm_vm_init derives PLK_TEXT_EXEC from the end of
            # kernel LAST, and PLK_DATA_CONST from LASTDATA_CONST. A layout
            # without overlaps can still hide live kexts from those ranges.
            last = self.end('__LAST')
            if self.end('__TEXT_EXEC') > self.placements['__KLD'] or self.end('__KLD') > last:
                raise ValueError('Kernel LAST must follow all source executable segments')
            if any(begin < last for begin, end, owner in self.retained_code):
                raise ValueError('Retained kext code precedes the Darwin24 LAST boundary')
            for name in ('__PLK_TEXT_EXEC', '__PLK_DATA_CONST', '__PRELINK_DATA'):
                if self.segment(name)['size']:
                    raise ValueError('Darwin24 fileset requires an empty kernel marker: '+name)
            if self.placements['__PRELINK_DATA'] != self.end('__DATA'):
                raise ValueError('Retained kext data must follow the source DATA marker')
            data = self.roots['__DATA']
            if any(begin < self.end('__DATA') for begin, end in self.occupied
                   if data['va'] <= begin < data['va']+data['size']):
                raise ValueError('Source DATA end excludes retained writable kext data')

    import fileset_segmented
    fileset_segmented.Layout = PongLayout
    return PongLayout
