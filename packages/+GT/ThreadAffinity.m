classdef ThreadAffinity < handle
    properties
        realtimeCpuPool int32 {mustBeVector(realtimeCpuPool, "allow-all-empties"), mustBeNonnegative} = int32.empty();
        backgroundCpuPool int32 {mustBeVector(backgroundCpuPool, "allow-all-empties"), mustBeNonnegative} = int32.empty();
    end
end
