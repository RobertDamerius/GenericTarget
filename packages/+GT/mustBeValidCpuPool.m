function mustBeValidCpuPool(x)
    % Argument validation function for non-negative int32 CPU index vectors.
    if (~isa(x, 'int32'))
        error('ThreadAffinityValidator:invalidType', 'CPU pools must be int32 vectors.');
    end
    if (~isempty(x) && ~isvector(x))
        error('ThreadAffinityValidator:invalidShape', 'CPU pools must be vectors or empty.');
    end
    if (~isempty(x) && any(x < 0))
        error('ThreadAffinityValidator:negativeIndex', 'CPU indices must be non-negative.');
    end
end
