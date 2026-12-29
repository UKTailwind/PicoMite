/* ftmodule_ttf.h: the modules of ttf.mod's FreeType (apps/ttf/make.py names it as FT_CONFIG_MODULES_H):
   TrueType fonts, their tables, and the anti-aliasing rasteriser. MIT License, as loader/pmimg.h. */
FT_USE_MODULE( FT_Driver_ClassRec, tt_driver_class )
FT_USE_MODULE( FT_Module_Class, sfnt_module_class )
FT_USE_MODULE( FT_Renderer_Class, ft_smooth_renderer_class )
