classdef ThreadAffinity < handle
    properties
        realtimeCpuPool {GT.mustBeValidCpuPool} = int32.empty();
        backgroundCpuPool {GT.mustBeValidCpuPool} = int32.empty();
    end
end
