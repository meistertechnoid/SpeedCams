// ID6 Light, ARM EABI. Read only compiler-described functions in the installed
// executable. No firmware label, image digest, fixed base or code writes.
typedef unsigned U32;
typedef unsigned char *(*Hash)(const unsigned char *, size_t, unsigned char *);

struct Id6Image {
    const unsigned char *data;
    U32 size;
    const Elf32_Phdr *text;
    Hash hash;

    const U32 *view(U32 address, U32 bytes) const {
        if (!text || address < text->p_vaddr || address % 4) return 0;
        U32 pos = address - text->p_vaddr;
        if (pos > text->p_filesz || bytes > text->p_filesz-pos) return 0;
        return reinterpret_cast<const U32 *>(data + text->p_offset + pos);
    }

    // Compare the entire instruction sequence excluding the literal pool.
    // BL distances depend on link order. Keep the opcode and condition.
    bool compatible(U32 address, U32 bytes, const char *expected) const {
        const U32 *src = view(address, bytes);
        U32 words[384];
        if (!src || bytes > sizeof(words)) return false;
        for (U32 i=0; i<bytes/4; ++i) {
            U32 op = src[i];
            words[i] = (op & 0x0f000000) == 0x0b000000 ? op & 0xff000000 : op;
        }
        unsigned char digest[32];
        if (!hash(reinterpret_cast<const unsigned char *>(words), bytes, digest)) return false;
        const char digits[] = "0123456789abcdef";
        for (U32 i=0; i<32; ++i)
            if (expected[2*i]!=digits[digest[i]>>4] || expected[2*i+1]!=digits[digest[i]&15])
                return false;
        return true;
    }

    static U32 location(const U32 *index, U32 base, U32 i) {
        return (base + i*8 + index[i*2]) & 0x7fffffff;
    }

    bool controllerType(U32 addr) const {
        const U32 *table = view(addr, 156);
        const U32 *rtti = table ? view(table[37]-4, 4) : 0;
        const U32 *info = rtti ? view(*rtti, 8) : 0;
        static const char name[] = "21CHmiPadControllerBase";
        const U32 *str = info ? view(info[1] & ~3u, sizeof(name)+3) : 0;
        return str && !memcmp(reinterpret_cast<const char *>(str)+(info[1]&3),name,sizeof(name));
    }

    bool bind(Api &next) {
        if (size < sizeof(Elf32_Ehdr)) return false;
        const Elf32_Ehdr &e = *reinterpret_cast<const Elf32_Ehdr *>(data);
        if (memcmp(e.e_ident,"\177ELF\1\1",6) || e.e_type != ET_EXEC || e.e_machine != EM_ARM ||
            e.e_phentsize != sizeof(Elf32_Phdr) || e.e_phoff % 4 || e.e_phoff >= size ||
            e.e_phnum > (size-e.e_phoff)/sizeof(Elf32_Phdr)) return false;
        const Elf32_Phdr *ph = reinterpret_cast<const Elf32_Phdr *>(data+e.e_phoff);
        const Elf32_Phdr *unwind = 0;
        for (U32 k=0; k<e.e_phnum; ++k) {
            if (ph[k].p_offset > size || ph[k].p_filesz > size-ph[k].p_offset) return false;
            if (ph[k].p_type == 0x70000001) unwind = ph+k; // PT_ARM_EXIDX
            if (ph[k].p_type == PT_LOAD && (ph[k].p_flags & PF_X)) {
                if (text || ph[k].p_offset%4 || ph[k].p_vaddr%4) return false;
                text = ph+k;
            }
        }
        if (!unwind || !text || unwind->p_filesz%8 || unwind->p_filesz > 8*1024*1024) return false;
        const U32 *idx = view(unwind->p_vaddr,unwind->p_filesz);
        if (!idx || reinterpret_cast<const unsigned char *>(idx)!=data+unwind->p_offset) return false;
        const U32 *mgr = reinterpret_cast<const U32 *>(symbol("_ZTV14CHmiPadManager"));
        const U32 *ui = reinterpret_cast<const U32 *>(symbol("_ZTV13CHmiUIFactory"));
        if (!mgr || !ui || !symbol("_ZTV16CHmiSceneManager") ||
            !symbol("_ZTV25CHmiPadControllerAbstract")) return false;
        // Check the operations that depend on the layout of the menu and factory.
        if (!compatible(mgr[2+2],1444,"37946735f33a1132cf18bc8387567e596cf042fd3b739bb69e47dd96aab1d650") ||
            !compatible(mgr[2+17],216,"446e6c8d78e7c6c44d98075cd82eb47db497dd25ba472147989ff8160188da95") ||
            !compatible(ui[2+2],436,"2d3fb7c6a6a6419504a30d5117e7e072d33c5f09dcd40df0f6aca942662c581e"))
            return false;
        for (U32 i=0; i+1<unwind->p_filesz/8; ++i) {
            U32 a = location(idx,unwind->p_vaddr,i);
            U32 end = location(idx,unwind->p_vaddr,i+1);
            if (end<=a || !view(a,end-a)) return false;
            switch (end-a) {
            case 648:
                if (compatible(a,628,"55655c951ef249c287fb66e4ab43a749df3d3989858faf0e4eb1c73e62155c90")) {
                    if (next.getFocus) return false;
                    next.getFocus = a;
                }
                break;
            case 156:
                if (controllerType(a) && compatible(a,148,"1242c5d4d06ac11a7d35c99dd44bd04b5e6f208dfa595a85170f536528e190cb")) {
                    // C1/C2 constructors may be aliases. Accept only equivalent implementations.
                    if (next.initController && !equivalentConstructors(next.initController,a)) return false;
                    next.initController = a;
                }
                break;
            case 584:
                if (compatible(a,548,"29bce10a71c0858c9c394618d65f4260eaf117fb81663089d08234d2a30590c6")) {
                    // Only the UTF-16 overload calls the verified text writer.
                    U32 branch = *view(a+248,4);
                    if (branch>>24 != 0xeb) return false;
                    U32 dest = a+256 + (static_cast<int>(branch<<8)>>6);
                    if (!compatible(dest,692,"42e82ac1fba9efcc4a92981cc0c075667c8316a15c1a11342cf27dcd3853e523")) break;
                    if (next.setCell) return false;
                    next.setCell = a;
                }
                break;
            case 128:
                if (compatible(a,108,"15b86e4b490976d1d607571911e27eb1d5d42fa11dd122c80fc236c664536d04")) {
                    if (next.requestFrame) return false;
                    next.requestFrame = a;
                }
                break;
            }
        }
        return next.getFocus && next.initController && next.setCell && next.requestFrame;
    }

    bool equivalentConstructors(U32 a, U32 b) const {
        const U32 *x = view(a,156), *y = view(b,156);
        if (!x || !y) return false;
        for (U32 i=0;i<39;++i) {
            if (i<37 && (x[i]>>24)==0xeb) {
                if (a+(x[i]<<2)!=b+(y[i]<<2)) return false;
            } else if (x[i]!=y[i]) return false;
        }
        return true;
    }
};

static bool bindPrivate(Api &next) {
    int fd = open("/opt/hmi/ID5/bin/HmiMain3D", O_RDONLY);
    if (fd < 0) return false;
    struct stat st;
    if (fstat(fd,&st) || st.st_size<=0 || st.st_size>256*1024*1024) { close(fd); return false; }
    void *base = mmap(0,st.st_size,PROT_READ,MAP_PRIVATE,fd,0);
    close(fd);
    if (base==MAP_FAILED) return false;
    void *lib = dlopen("libcrypto.so.2",RTLD_NOW|RTLD_LOCAL);
    if (!lib) lib = dlopen("libcrypto.so.1",RTLD_NOW|RTLD_LOCAL);
    bool ok = false;
    if (lib) {
        Id6Image image = {static_cast<const unsigned char *>(base), static_cast<U32>(st.st_size),
                          0,reinterpret_cast<Hash>(dlsym(lib,"SHA256"))};
        ok = image.hash && image.bind(next);
        dlclose(lib);
    }
    munmap(base,st.st_size);
    return ok;
}