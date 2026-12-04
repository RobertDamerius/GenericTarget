function mustBeValidCustomCode(x)
    % Argument validation function for the unique custom-code file list.
    if (~iscell(x))
        error('CustomCodeValidator:invalidType', 'Custom code must be a cell array of character vectors.');
    end
    for i = 1:numel(x)
        if (~ischar(x{i}) || (~isvector(x{i}) && ~isempty(x{i})))
            error('CustomCodeValidator:invalidType', 'Custom code must be a cell array of character vectors.');
        end
    end
    if (numel(x) ~= numel(unique(x)))
        error('CustomCodeValidator:duplicateFile', 'Custom code entries must be unique.');
    end
end
