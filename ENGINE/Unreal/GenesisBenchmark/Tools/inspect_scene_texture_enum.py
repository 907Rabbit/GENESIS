import unreal
unreal.log("GN001_R6A SceneTextureId: {}".format([x for x in dir(unreal.SceneTextureId) if "POST" in x.upper() or "SCENE" in x.upper()]))
unreal.log("GN001_R6A SceneTextureId dict: {}".format(getattr(unreal.SceneTextureId, "__dict__", {})))
