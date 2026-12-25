# Dalla cartella di DwarfStar: make -f Makefile -f sonda.mk sonda-ds4 CUDA_ARCH=sm_89
sonda-ds4: sonda_ds4.o $(CORE_OBJS)
	$(DS4_LINK) -o $@ $^ $(DS4_LINK_LIBS)

sonda_ds4.o: sonda_ds4.c ds4.h
	$(CC) $(CFLAGS) -c -o $@ $<

sonda-ds4-cpu: sonda_ds4.c ds4.h $(CPU_CORE_OBJS)
	$(CC) $(CFLAGS) -DDS4_NO_GPU -o $@ sonda_ds4.c $(CPU_CORE_OBJS) $(LDLIBS)
