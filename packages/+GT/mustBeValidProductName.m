function mustBeValidProductName(x)
    % Argument validation function for target executable names.
    if (~ischar(x) || (~isvector(x) && ~isempty(x)) || ~isvarname(x))
        error('NameValidator:invalidProductName', 'Target product name must be a valid MATLAB variable name.');
    end
end
