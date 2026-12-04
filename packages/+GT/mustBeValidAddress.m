function mustBeValidAddress(x)
    % Argument validation function to check whether a target address is a shell-safe character vector.
    if (~ischar(x) || (~isvector(x) && ~isempty(x)))
        error('SSHValidator:invalidAddress', 'Target address must be a character vector.');
    end
    if (isempty(x))
        return;
    end
    if (isempty(regexp(x, '^[A-Za-z0-9_.:+][A-Za-z0-9_.:+-]*$', 'once')) && isempty(regexp(x, '^:[A-Za-z0-9_.:+-]+$', 'once')))
        error('SSHValidator:invalidAddress', 'Target address may contain only letters, numbers, underscore, dot, colon, plus, and hyphen.');
    end
end
