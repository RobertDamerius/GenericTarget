function mustBeValidCompilerFlagList(x)
    % Argument validation function for unique compiler and linker flag lists.
    if (~iscell(x))
        error('CompilerFlagsValidator:invalidType', 'Compiler and linker flags must be a cell array of character vectors.');
    end
    for i = 1:numel(x)
        if (~ischar(x{i}) || (~isvector(x{i}) && ~isempty(x{i})))
            error('CompilerFlagsValidator:invalidType', 'Compiler and linker flags must be a cell array of character vectors.');
        end
    end
    if (numel(x) ~= numel(unique(x)))
        error('CompilerFlagsValidator:duplicateValue', 'Compiler and linker flag entries must be unique.');
    end
end
