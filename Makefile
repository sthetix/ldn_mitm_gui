SUBFOLDERS := overlay

OUTDIR		:=	out
SD_ROOT     :=  $(OUTDIR)/sd
OVERLAY_DIR :=  $(SD_ROOT)/switch/.overlays

all: PACK

$(SUBFOLDERS):
	$(MAKE) -C $@ $(MAKECMDGOALS)

#---------------------------------------------------------------------------------
PACK: $(SUBFOLDERS)
	@ mkdir -p $(OVERLAY_DIR)
	@ cp overlay/overlay.ovl $(OVERLAY_DIR)/ldnmitm_config.ovl
#---------------------------------------------------------------------------------

clean:
	@$(MAKE) -C overlay clean
	@rm -rf $(OUTDIR)

.PHONY: all clean $(SUBFOLDERS)
