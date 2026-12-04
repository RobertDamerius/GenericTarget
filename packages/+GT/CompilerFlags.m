classdef CompilerFlags < handle
    properties
        DEBUG_MODE (1,1) logical = false;
        LD_LIBS {GT.mustBeValidCompilerFlagList} = cell.empty();
        CC_SYMBOLS {GT.mustBeValidCompilerFlagList} = cell.empty();
        CC_FLAGS {GT.mustBeValidCompilerFlagList} = cell.empty();
        CPP_FLAGS {GT.mustBeValidCompilerFlagList} = cell.empty();
        LD_FLAGS {GT.mustBeValidCompilerFlagList} = cell.empty();
        INCLUDE_PATHS {GT.mustBeValidCompilerFlagList} = cell.empty();
        LIBRARY_PATHS {GT.mustBeValidCompilerFlagList} = cell.empty();
    end
end
